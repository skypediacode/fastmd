use crate::math::Protected;
use dom_query::{Document, Selection};
use dom_smoothie::Readability;
use encoding_rs::Encoding;
use std::io::{self, BufRead, Read, Write};
use url::Url;

const MAX_BYTES: usize = 8 * 1024 * 1024;

// Never put the URL (which can contain private query parameters) on the command line.
pub fn run(main_only: bool) -> io::Result<()> {
    let mut input = io::stdin().lock();
    let mut address = String::new();
    let mut charset = String::new();
    input.read_line(&mut address)?;
    input.read_line(&mut charset)?;
    let mut bytes = Vec::new();
    input.take(MAX_BYTES as u64 + 1).read_to_end(&mut bytes)?;
    if bytes.len() > MAX_BYTES {
        std::process::exit(2);
    }
    let page = Url::parse(address.trim()).map_err(io::Error::other)?;
    let encoding = Encoding::for_label(charset.trim().as_bytes()).unwrap_or(encoding_rs::UTF_8);
    let (html, _, _) = encoding.decode(&bytes);
    let md = convert(&html, &page, main_only);
    if md.len() > MAX_BYTES {
        std::process::exit(2);
    }
    io::stdout().lock().write_all(md.as_bytes())
}

fn web_url(base: &Url, value: &str) -> Option<Url> {
    let url = base.join(value.trim()).ok()?;
    (matches!(url.scheme(), "http" | "https")
        && url.username().is_empty()
        && url.password().is_none())
    .then_some(url)
}

fn convert(html: &str, page: &Url, main_only: bool) -> String {
    let doc = Document::from(html);
    // Before scripts and hidden nodes go (MathJax and KaTeX keep TeX there)
    // and before Markdown escaping.
    let math = Protected::protect(&doc, &[html, page.as_str()]);
    let md = extract(&doc, page, main_only);
    math.restore(&md)
}

fn extract(doc: &Document, page: &Url, main_only: bool) -> String {
    let base = doc
        .select("base[href]")
        .attr("href")
        .and_then(|href| web_url(page, &href))
        .unwrap_or_else(|| page.clone());
    doc.select("script, style, template, noscript, iframe, object, embed, svg, canvas, [hidden], [aria-hidden=true]").remove();
    if main_only {
        doc.select("nav, aside, footer, dialog, [role=navigation], [role=contentinfo], .cookie-banner, .mw-editsection, a.headerlink").remove();
    }
    let heading = doc.select("h1").first();
    let heading = if heading.is_empty() {
        doc.select("title").first()
    } else {
        heading
    };
    // A heading outside the extracted article can contain relative permalink anchors.
    // Serialize just its visible text with Markdown escaping.
    let plain_title = Document::from("<p></p>");
    let title = plain_title.select("p");
    title.set_text(&heading.text());
    let title = title
        .nodes()
        .first()
        .map(|node| {
            node.md(None)
                .split_whitespace()
                .collect::<Vec<_>>()
                .join(" ")
        })
        .unwrap_or_default();
    if main_only {
        // Score paragraphs and their ancestors with Readability. Short reference pages
        // sometimes lose their only table or code sample. Keep the cleaned body then.
        if let Ok(article) =
            Readability::with_document(doc.clone(), None, None).and_then(Readability::extract)
        {
            let content = article.selection();
            if !content.text().trim().is_empty()
                && ["pre", "table"]
                    .iter()
                    .all(|tag| doc.select(tag).is_empty() || !content.select(tag).is_empty())
            {
                return render_content(content, &base, &title);
            }
        }
    }
    render_content(doc.select("body"), &base, &title)
}

fn render_content(content: Selection<'_>, base: &Url, title: &str) -> String {
    // Bound URL expansion before serialization (many tiny links and one huge base).
    let mut remaining = MAX_BYTES;
    for (selector, attr) in [("a", "href"), ("img", "src")] {
        for node in content.select(selector).iter() {
            let value = node.attr(attr).or_else(|| node.attr("data-src"));
            let url = value
                .as_deref()
                .filter(|v| !v.trim().is_empty())
                .and_then(|v| web_url(base, v));
            if let Some(url) = url {
                let Some(left) = remaining.checked_sub(url.as_str().len()) else {
                    return String::new();
                };
                remaining = left;
                node.set_attr(attr, url.as_str());
            } else {
                if attr == "src" {
                    node.set_text(&node.attr_or("alt", ""));
                }
                node.rename("span");
            }
        }
    }

    let Some(root) = content.nodes().first() else {
        return String::new();
    };
    let md = root.md(None);
    let md = md.trim();
    if !md.is_empty() && !title.is_empty() && content.select("h1").is_empty() {
        format!("# {title}\n\n{md}")
    } else {
        md.to_owned()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn render(html: &str, main: bool) -> String {
        convert(
            html,
            &Url::parse("https://example.org/docs/page").unwrap(),
            main,
        )
    }

    #[test]
    fn article_and_full_page() {
        let html = "<title>Guide</title><nav>Menu</nav><article><p>Hello</p><aside>Ad</aside>
            <div class='cookie-banner'>Cookies</div><script>bad()</script></article><footer>More</footer>";
        assert_eq!(render(html, true), "# Guide\n\nHello");
        let full = render(html, false);
        assert!(full.contains("Menu") && full.contains("More") && !full.contains("bad()"));
        assert!(render("<script>bad()</script>", true).is_empty());
    }

    #[test]
    fn documentation() {
        let md = render(
            "<main><h1>API</h1><ul><li>Item</li></ul><blockquote>Note</blockquote>
            <pre><code>x = 1</code></pre><table><tr><th>Key</th></tr><tr><td>ID</td></tr></table>
            <a href='../ref'>Ref</a><img src='pic.png'></main>",
            true,
        );
        for part in [
            "# API",
            "Item",
            "> Note",
            "```",
            "|",
            "ID",
            "https://example.org/ref",
            "https://example.org/docs/pic.png",
        ] {
            assert!(md.contains(part), "{md}");
        }
    }

    #[test]
    fn non_semantic_article() {
        let prose =
            "An independent paragraph of useful reporting, with details and analysis. ".repeat(10);
        let html = format!(
            "<title>Feature</title><div><div><a href='/'>Home</a></div>
            <div><p>{prose}</p><p>{prose}</p></div><div><a href='/'>Subscribe</a></div></div>"
        );
        let md = render(&html, true);
        assert!(
            md.contains("useful reporting") && !md.contains("Subscribe"),
            "{md}"
        );
    }

    #[test]
    fn wiki_and_base() {
        let md = render(
            "<base href='/wiki/'><h1>Title</h1><div id='mw-content-text'>
            <a href='Page#one'>See</a><a href='javascript:bad()'>Text</a>
            <img src='file:///bad' alt='Alt'><span class='mw-editsection'>Edit</span></div>",
            true,
        );
        assert!(
            md.starts_with("# Title")
                && md.contains("https://example.org/wiki/Page#one")
                && md.contains("Text")
                && !md.contains("bad")
                && !md.contains("Edit"),
            "{md}"
        );
    }

    #[test]
    fn mathjax_source_text() {
        // Minimal reproduction of loigiaihay.com: MathJax 2 source as plain text.
        let html = r"<title>Đề thi</title><article><h1>Đề thi</h1>
            <p>a) Giải phương trình \({x^2} - 3x = 4\).</p>
            <p>b) Giải hệ phương trình \(\left\{ \begin{array}{l}2x - 5 - y = 0\\5x + 3y = 18\end{array} \right.\).</p>
            <p>Rút gọn \(P = \dfrac{{2\sqrt a}}{{\sqrt a + 3}}\) với \(a \ge 0,\,\,a \ne 9\), \({x_1},\,{x_2}\) và \(|x| * 2\).</p>
            </article>";
        for main in [true, false] {
            let md = render(html, main);
            for part in [
                "Giải phương trình ${x^2} - 3x = 4$.",
                r"$\left\{ \begin{array}{l}2x - 5 - y = 0\\5x + 3y = 18\end{array} \right.$.",
                r"Rút gọn $P = \dfrac{{2\sqrt a}}{{\sqrt a + 3}}$ với $a \ge 0,\,\,a \ne 9$, ${x_1},\,{x_2}$ và $|x| * 2$.",
            ] {
                assert!(md.contains(part), "{main}: {md}");
            }
            assert!(!md.contains("FMDMATH") && !md.contains(r"\\("), "{md}");
        }
    }

    #[test]
    fn display_math_blocks() {
        let md = render(
            r"<main><p>Ta có</p><p>\[\begin{array}{l}x = 1\\

y = 2\end{array}\]</p><p>và $$a_1^2$$ cùng $$ b $$ trong câu.</p>
            <ul><li><p>Mục</p><p>\[
  x_*
\]</p></li></ul><blockquote><p>\[q\]</p></blockquote></main>",
            false,
        );
        for part in [
            "$$\n\\begin{array}{l}x = 1\\\\\ny = 2\\end{array}\n$$",
            "và $$a_1^2$$ cùng $$b$$ trong câu.",
            "  $$\n    x_*\n  $$",
            "> $$\n> q\n> $$",
        ] {
            assert!(md.contains(part), "{md}");
        }
    }

    #[test]
    fn dollar_math_and_currency() {
        let md = render(
            r"<p>Giá $5 và $10, chi phí $20$ không phải. Còn $a_b^*$ và \(x\)2, $y$2 là văn bản.</p>
              <p>Tiền \$x\$ và $ y $ giữ nguyên.</p>",
            false,
        );
        assert!(md.contains("Giá $5 và $10, chi phí $20$"), "{md}");
        assert!(
            md.contains("Còn $a_b^*$ và \\(x\\)2, $y$2 là văn bản."),
            "{md}"
        );
        assert!(!md.contains("$a\\_b"), "{md}");
        assert!(md.contains("$ y $"), "{md}");
    }

    #[test]
    fn code_urls_and_backslashes_untouched() {
        let html = r"<p>Code <code>\(x_1\)</code> and <a href='https://example.org/a_b?c=$d$'>link</a>
            path C:\Users\me\file_name.txt, unmatched \( a_b and \[ c, escaped \\(d\\).</p>
            <pre><code>$$ a_b $$ \[x\]</code></pre>";
        let md = render(html, false);
        let before = r"Code `\(x_1\)` and [link](https://example.org/a_b?c=$d$)";
        assert!(md.contains(before), "{md}");
        assert!(md.contains(r"C:\\Users\\me\\file\_name.txt"), "{md}");
        assert!(
            md.contains(r"unmatched \\( a\_b and \\\[ c, escaped \\\\(d\\\\)."),
            "{md}"
        );
        assert!(md.contains("$$ a_b $$ \\[x\\]"), "{md}");
        assert!(!md.contains("$d\\\\"), "{md}");
    }

    #[test]
    fn mathjax_scripts() {
        let md = render(
            r#"<p>Let <span class="MathJax_Preview">x</span><span class="MathJax" id="MathJax-Element-1-Frame">rendered</span><script type="math/tex" id="MathJax-Element-1">x_1^2</script> hold.</p>
            <div class="MathJax_Display">big rendered</div><script type="math/tex; mode=display">\sum_{i=1}^n i</script>
            <script type="math/asciimath">sum</script>"#,
            false,
        );
        assert!(md.contains("Let $x_1^2$ hold."), "{md}");
        assert!(md.contains("$$\n\\sum_{i=1}^n i\n$$"), "{md}");
        assert!(!md.contains("rendered") && !md.contains("sum\n"), "{md}");
    }

    #[test]
    fn katex_and_mathml_annotations() {
        let katex = |tex: &str| {
            format!(
                r#"<span class="katex"><span class="katex-mathml"><math><semantics><mrow><mi>x</mi></mrow><annotation encoding="application/x-tex">{tex}</annotation></semantics></math></span><span class="katex-html" aria-hidden="true"><span class="mord">VISIBLE</span></span></span>"#
            )
        };
        let html = format!(
            r#"<p>Inline {} and {} here.</p><p><span class="katex-display">{}</span></p>
            <p>MathML <math display="block"><semantics><mi>y</mi><annotation encoding="TeX">\frac{{a}}{{b}}</annotation></semantics></math></p>
            <p>Plain <math><mi>z</mi></math> stays.</p>"#,
            katex(r"\alpha_1"),
            katex(r"a &lt; b"),
            katex(r"\int_0^1 f")
        );
        for main in [true, false] {
            let md = render(&html, main);
            for part in [
                r"Inline $\alpha_1$ and $a < b$ here.",
                "$$\n\\int_0^1 f\n$$",
                r"MathML $$\frac{a}{b}$$",
                "Plain z stays.",
            ] {
                assert!(md.contains(part), "{main}: {md}");
            }
            assert!(!md.contains("VISIBLE"), "{md}");
        }
    }

    #[test]
    fn page_without_math_unchanged() {
        let html = "<article><h1>Plain</h1><p>Snake_case *stars* [brackets] | pipes \\ slash.</p></article>";
        let md = render(html, false);
        assert!(
            md.contains(r"Snake\_case \*stars\* \[brackets\] \| pipes \\ slash."),
            "{md}"
        );
    }
}
