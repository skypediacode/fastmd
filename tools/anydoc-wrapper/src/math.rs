//! Math in imported web pages.
//!
//! The TeX a page carries (MathJax source text and scripts, KaTeX and MathML
//! annotations) would otherwise be escaped by the Markdown serializer or
//! dropped with scripts and hidden nodes. `protect` swaps each expression for
//! an alphanumeric placeholder before any of that runs; `restore` writes it
//! back after serialization with `$...$` / `$$...$$` delimiters. Only the
//! delimiters and insignificant whitespace change, never the TeX itself.

use dom_query::{Document, NodeRef};

struct Item {
    tex: String,
    display: bool,
}

pub struct Protected {
    prefix: String,
    items: Vec<Item>,
}

const TEX_ENCODINGS: [&str; 3] = ["application/x-tex", "application/x-latex", "tex"];

fn unique_prefix(sources: &[&str]) -> String {
    let mut prefix = String::from("FMDMATH");
    while sources.iter().any(|s| s.contains(prefix.as_str())) {
        prefix.push('Q');
    }
    prefix
}

fn annotation(node: &NodeRef) -> Option<String> {
    node.descendants_it()
        .filter(|n| n.has_name("annotation"))
        .find_map(|a| {
            let encoding = a.attr("encoding")?.trim().to_ascii_lowercase();
            TEX_ENCODINGS
                .contains(&encoding.as_str())
                .then(|| a.text().to_string())
                .filter(|tex| !tex.trim().is_empty())
        })
}

fn in_code(node: &NodeRef) -> bool {
    node.ancestors_it(None).any(|a| {
        ["pre", "code", "kbd", "samp", "textarea", "script", "style"]
            .iter()
            .any(|name| a.has_name(name))
    })
}

fn next_char(text: &str, at: usize) -> Option<char> {
    text.get(at..).and_then(|s| s.chars().next())
}

fn prev_char(text: &str, at: usize) -> Option<char> {
    text.get(..at).and_then(|s| s.chars().next_back())
}

// `\(`...`\)` or `\[`...`\]`. A backslash pair is skipped, so `\\)` does not
// close; a second opener before the closer leaves the first one literal.
fn backslash_closer(b: &[u8], from: usize, open: u8, close: u8) -> Option<usize> {
    let mut j = from;
    while j + 1 < b.len() {
        if b[j] == b'\\' {
            if b[j + 1] == close {
                return Some(j);
            }
            if b[j + 1] == open {
                return None;
            }
            j += 2;
        } else {
            j += 1;
        }
    }
    None
}

// Pandoc's tex_math_dollars rule, as FastMD reads it: the next unescaped `$`
// must be able to close, otherwise the opener is literal (currency).
fn dollar_closer(text: &str, open: usize) -> Option<usize> {
    if next_char(text, open + 1).is_none_or(char::is_whitespace) {
        return None;
    }
    let b = text.as_bytes();
    let mut j = open + 1;
    while j < b.len() {
        match b[j] {
            b'\\' => j += 2,
            b'$' => {
                let closes = prev_char(text, j).is_some_and(|c| !c.is_whitespace())
                    && !b
                        .get(j + 1)
                        .is_some_and(|c| c.is_ascii_digit() || *c == b'$');
                return closes.then_some(j);
            }
            _ => j += 1,
        }
    }
    None
}

fn double_dollar_closer(b: &[u8], from: usize) -> Option<usize> {
    let mut j = from;
    while j + 1 < b.len() {
        match b[j] {
            b'\\' => j += 2,
            b'$' if b[j + 1] == b'$' => return Some(j),
            _ => j += 1,
        }
    }
    None
}

impl Protected {
    fn placeholder(&mut self, tex: String, display: bool) -> String {
        self.items.push(Item { tex, display });
        format!("{}{}Z", self.prefix, self.items.len() - 1)
    }

    fn replace(&mut self, doc: &Document, node: &NodeRef, tex: String, display: bool) {
        let text = self.placeholder(tex, display);
        let text = doc.tree.new_text(text);
        node.replace_with(&text);
    }

    // Returns the text with its expressions replaced, or None if it has none.
    fn scan(&mut self, text: &str) -> Option<String> {
        let b = text.as_bytes();
        let mut out = String::new();
        let mut last = 0;
        let mut i = 0;
        while i < b.len() {
            let found = match b[i] {
                b'\\' => match b.get(i + 1) {
                    Some(&open @ (b'(' | b'[')) => {
                        let close = if open == b'(' { b')' } else { b']' };
                        backslash_closer(b, i + 2, open, close)
                            .map(|end| (i + 2, end, end + 2, open == b'['))
                    }
                    _ => None,
                },
                b'$' if b.get(i + 1) == Some(&b'$') => {
                    double_dollar_closer(b, i + 2).map(|end| (i + 2, end, end + 2, true))
                }
                b'$' => dollar_closer(text, i).map(|end| (i + 1, end, end + 1, false)),
                _ => None,
            };
            match found {
                Some((start, end, next, display)) if !text[start..end].trim().is_empty() => {
                    out.push_str(&text[last..i]);
                    let placeholder = self.placeholder(text[start..end].to_owned(), display);
                    out.push_str(&placeholder);
                    i = next;
                    last = next;
                }
                // Skip an escaped character (`\\(`, `\$`) or an unmatched `$$`.
                _ if b[i] == b'\\' || (b[i] == b'$' && b.get(i + 1) == Some(&b'$')) => i += 2,
                _ => i += 1,
            }
        }
        (last > 0).then(|| {
            out.push_str(&text[last..]);
            out
        })
    }

    pub fn protect(doc: &Document, sources: &[&str]) -> Self {
        let mut protected = Self {
            prefix: unique_prefix(sources),
            items: Vec::new(),
        };

        let scripts = doc.select(r#"script[type^="math/tex"]"#);
        if !scripts.is_empty() {
            // MathJax's typeset copy sits beside each source script.
            doc.select(
                ".MathJax_Preview, .MathJax, .MathJax_Display, .MathJax_SVG, \
                 .MathJax_SVG_Display, .MathJax_CHTML, .MathJax_MathML, .MJXc-display",
            )
            .remove();
            for node in scripts.nodes() {
                let tex = node.text().to_string();
                if !tex.trim().is_empty() {
                    let display = node
                        .attr("type")
                        .is_some_and(|t| t.contains("mode=display"));
                    protected.replace(doc, node, tex, display);
                }
            }
        }

        // One placeholder per KaTeX node: its visible .katex-html copy goes with it.
        for (selector, display) in [
            (".katex-display", Some(true)),
            (".katex", Some(false)),
            ("math", None),
        ] {
            for node in doc.select(selector).nodes() {
                if let Some(tex) = annotation(node) {
                    let display = display.unwrap_or_else(|| {
                        node.attr("display")
                            .is_some_and(|d| d.eq_ignore_ascii_case("block"))
                    });
                    protected.replace(doc, node, tex, display);
                }
            }
        }

        let texts: Vec<_> = doc
            .root()
            .descendants_it()
            .filter(|n| n.is_text())
            .collect();
        for node in texts {
            let text = node.text();
            if (text.contains('\\') || text.contains('$'))
                && !in_code(&node)
                && let Some(replaced) = protected.scan(&text)
            {
                node.set_text(replaced);
            }
        }
        protected
    }

    pub fn restore(&self, md: &str) -> String {
        if self.items.is_empty() {
            return md.to_owned();
        }
        let mut out = String::with_capacity(md.len());
        let mut rest = md;
        while let Some(pos) = rest.find(self.prefix.as_str()) {
            let after = &rest[pos + self.prefix.len()..];
            let digits = after.bytes().take_while(u8::is_ascii_digit).count();
            let item = (after.as_bytes().get(digits) == Some(&b'Z'))
                .then(|| after[..digits].parse::<usize>().ok())
                .flatten()
                .and_then(|index| self.items.get(index));
            let Some(item) = item else {
                out.push_str(&rest[..pos + self.prefix.len()]);
                rest = after;
                continue;
            };
            out.push_str(&rest[..pos]);
            rest = &after[digits + 1..];
            item.write(&mut out, rest);
        }
        out.push_str(rest);
        out
    }
}

impl Item {
    fn write(&self, out: &mut String, tail: &str) {
        let line = &out[out.rfind('\n').map_or(0, |n| n + 1)..];
        let rest_of_line = tail.split('\n').next().unwrap_or_default();
        // Only quote markers, list markers and indentation precede it.
        let alone = self.display
            && rest_of_line.trim().is_empty()
            && line
                .chars()
                .all(|c| c.is_whitespace() || c.is_ascii_digit() || ">-*+.)".contains(c));
        if alone {
            let indent: String = line
                .chars()
                .map(|c| if c == '>' { '>' } else { ' ' })
                .collect();
            let (open, close) = if self.tex.contains("$$") {
                ("\\[", "\\]")
            } else {
                ("$$", "$$")
            };
            out.push_str(open);
            // A blank line would end the Markdown paragraph.
            for tex_line in self.tex.lines().filter(|l| !l.trim().is_empty()) {
                out.push('\n');
                out.push_str(&indent);
                out.push_str(tex_line);
            }
            out.push('\n');
            out.push_str(&indent);
            out.push_str(close);
            return;
        }

        // Running text: one line (list items, table rows), trimmed (`$ x $` is not math).
        let tex = self
            .tex
            .split('\n')
            .map(str::trim)
            .filter(|l| !l.is_empty())
            .collect::<Vec<_>>()
            .join(" ");
        let delimiter = if self.display { "$$" } else { "$" };
        let dollars = !tex.contains('$')
            && !tex.ends_with('\\')
            && !(!self.display && tail.starts_with(|c: char| c.is_ascii_digit()));
        let (open, close) = match (dollars, self.display) {
            (true, _) => (delimiter, delimiter),
            (false, false) => ("\\(", "\\)"),
            (false, true) => ("\\[", "\\]"),
        };
        out.push_str(open);
        out.push_str(&tex);
        out.push_str(close);
    }
}
