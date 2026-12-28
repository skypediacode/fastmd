//! Decides how a PDF is converted: whether every page with content has a usable
//! text layer, and which OCR language the other pages need.

use std::collections::HashSet;

use lopdf::{Document, ObjectId, content::Content};
use pdf_inspector::PageMarkdown;

pub enum Plan {
    /// Every page with content has reliable text; this is AnyDoc's Markdown.
    Text(String),
    /// At least one page has to be read with OCR.
    Mixed { pages: Vec<PageMarkdown>, blank: HashSet<u32> },
    Fail { code: &'static str, message: String },
}

pub fn plan(bytes: &[u8]) -> Plan {
    let direct = anydoc::to_markdown_bytes(bytes, anydoc::Format::Pdf);
    if let Err(e) = &direct
        && !matches!(e, anydoc::ConvertError::NeedsOcr { .. } | anydoc::ConvertError::Unsupported(_))
    {
        return Plan::Fail { code: e.code(), message: e.to_string() };
    }
    // AnyDoc returns no error for image-only pages in a mostly-text document,
    // so every page is checked here rather than trusting its success.
    let pages = match pdf_inspector::extract_pages_markdown_mem(bytes, None) {
        Ok(result) => result.pages,
        Err(e) => {
            return match direct {
                Ok(markdown) => Plan::Text(markdown),
                Err(_) => Plan::Fail { code: "malformed", message: e.to_string() },
            };
        }
    };
    let blank = blank_pages(bytes);
    let unread = pages.iter().any(|page| page.needs_ocr && !blank.contains(&page.page));
    match direct {
        Ok(markdown) if !unread => Plan::Text(markdown),
        Err(e @ anydoc::ConvertError::Unsupported(_)) if !unread => {
            Plan::Fail { code: e.code(), message: e.to_string() }
        }
        _ => Plan::Mixed { pages, blank },
    }
}

/// 0-based numbers of the pages that draw nothing, so there is nothing to lose.
/// Anything doubtful counts as content.
fn blank_pages(bytes: &[u8]) -> HashSet<u32> {
    let Ok(document) = Document::load_mem(bytes) else {
        return HashSet::new();
    };
    document
        .get_pages()
        .into_iter()
        .filter(|&(_, id)| is_blank(&document, id))
        .map(|(number, _)| number - 1)
        .collect()
}

fn is_blank(document: &Document, id: ObjectId) -> bool {
    let Ok(page) = document.get_dictionary(id) else {
        return false;
    };
    if page.has(b"Annots") {
        return false;
    }
    let Ok(data) = document.get_page_content(id) else {
        return false;
    };
    // Inline image data can end parsing early, hiding what follows it.
    if data.windows(2).any(|pair| pair == b"BI") {
        return false;
    }
    let Ok(content) = Content::decode(&data) else {
        return false;
    };
    !content.operations.iter().any(|operation| {
        matches!(
            operation.operator.as_str(),
            "Do" | "Tj" | "TJ" | "'" | "\"" | "S" | "s" | "f" | "F" | "f*" | "B" | "B*" | "b" | "b*" | "sh"
        )
    })
}

/// What a document's text tells about the OCR recognizer it needs: its writing
/// system, and its language where that can be told. English and Vietnamese are
/// apart from other Latin text because their recognizers are not
/// interchangeable: an English one loses Vietnamese tone marks.
#[derive(Debug, Clone, Copy, PartialEq)]
pub enum Script {
    /// Too little text to tell, as in a fully scanned document.
    Unknown,
    /// Latin letters in a language that could not be told.
    Latin,
    English,
    Vietnamese,
    Cyrillic,
    Greek,
    Arabic,
    Hebrew,
    Devanagari,
    Thai,
    Japanese,
    Korean,
    Chinese,
}

impl Script {
    pub fn detect(text: &str) -> Script {
        const MIN_LETTERS: usize = 20;
        let (mut letters, mut vietnamese, mut kana, mut han, mut accented) = (0, 0, 0, 0, 0);
        let mut others = [
            (Script::Cyrillic, 0),
            (Script::Greek, 0),
            (Script::Arabic, 0),
            (Script::Hebrew, 0),
            (Script::Devanagari, 0),
            (Script::Thai, 0),
            (Script::Korean, 0),
        ];
        for c in text.chars().filter(|c| c.is_alphabetic()) {
            letters += 1;
            let other = match c {
                'đ' | 'Đ' | 'ơ' | 'Ơ' | 'ư' | 'Ư' | '\u{1EA0}'..='\u{1EF9}' => {
                    vietnamese += 1;
                    continue;
                }
                '\u{3040}'..='\u{30FF}' => {
                    kana += 1;
                    continue;
                }
                '\u{3400}'..='\u{9FFF}' => {
                    han += 1;
                    continue;
                }
                '\u{0400}'..='\u{052F}' => Script::Cyrillic,
                '\u{0370}'..='\u{03FF}' => Script::Greek,
                '\u{0600}'..='\u{06FF}' => Script::Arabic,
                '\u{0590}'..='\u{05FF}' => Script::Hebrew,
                '\u{0900}'..='\u{097F}' => Script::Devanagari,
                '\u{0E00}'..='\u{0E7F}' => Script::Thai,
                '\u{1100}'..='\u{11FF}' | '\u{AC00}'..='\u{D7AF}' => Script::Korean,
                _ => {
                    accented += usize::from(!c.is_ascii());
                    continue;
                }
            };
            if let Some(entry) = others.iter_mut().find(|(script, _)| *script == other) {
                entry.1 += 1;
            }
        }
        if letters < MIN_LETTERS {
            return Script::Unknown;
        }
        if kana * 10 >= letters {
            return Script::Japanese;
        }
        if han * 10 >= letters * 3 {
            return Script::Chinese;
        }
        if let Some(&(script, _)) = others.iter().find(|(_, count)| count * 10 >= letters * 3) {
            return script;
        }
        if vietnamese >= 5 && vietnamese * 50 >= letters {
            return Script::Vietnamese;
        }
        if accented * 100 <= letters && reads_as_english(text) {
            return Script::English;
        }
        Script::Latin
    }

    /// The language to name when no installed recognizer fits.
    pub fn name(self) -> &'static str {
        match self {
            Script::Unknown => "any language",
            Script::Latin => "a Latin-alphabet language",
            Script::English => "English",
            Script::Vietnamese => "Vietnamese",
            Script::Cyrillic => "a Cyrillic-alphabet language",
            Script::Greek => "Greek",
            Script::Arabic => "Arabic",
            Script::Hebrew => "Hebrew",
            Script::Devanagari => "Hindi",
            Script::Thai => "Thai",
            Script::Japanese => "Japanese",
            Script::Korean => "Korean",
            Script::Chinese => "Chinese",
        }
    }

    fn read_by(self, tag: &str) -> bool {
        let primary = tag.split('-').next().unwrap_or_default();
        let cyrillic = matches!(primary, "ru" | "uk" | "bg" | "be" | "mk")
            || (primary == "sr" && tag.contains("Cyrl"));
        match self {
            Script::Unknown => true,
            Script::Latin | Script::English => {
                !cyrillic && !matches!(primary, "el" | "ar" | "fa" | "ur" | "he" | "hi" | "mr" | "ne" | "th")
            }
            Script::Vietnamese => primary == "vi",
            Script::Cyrillic => cyrillic,
            Script::Greek => primary == "el",
            Script::Arabic => matches!(primary, "ar" | "fa" | "ur"),
            Script::Hebrew => primary == "he",
            Script::Devanagari => matches!(primary, "hi" | "mr" | "ne"),
            Script::Thai => primary == "th",
            Script::Japanese => primary == "ja",
            Script::Korean => primary == "ko",
            Script::Chinese => matches!(primary, "zh" | "ja"),
        }
    }

    /// Whether reading with `tag` is known to be the document's own language.
    /// Otherwise the choice is a guess the user has to be told about: several
    /// languages share the script, or nothing showed which one this is.
    pub fn identifies(self, tag: &str) -> bool {
        match self {
            Script::Unknown | Script::Latin | Script::Cyrillic | Script::Arabic | Script::Devanagari
            | Script::Chinese => false,
            Script::English => tag.split('-').next() == Some("en"),
            _ => self.read_by(tag),
        }
    }

    /// Lower is better; `None` cannot read the document.
    fn rank(self, tag: &str) -> Option<u8> {
        if !self.read_by(tag) {
            return None;
        }
        if self.identifies(tag) {
            return Some(0);
        }
        // East Asian recognizers read Latin letters, but drop most accents.
        let east_asian = matches!(tag.split('-').next(), Some("zh" | "ja" | "ko"));
        Some(if east_asian && matches!(self, Script::Latin | Script::English) { 2 } else { 1 })
    }
}

/// Common words that other Latin-alphabet languages do not share. Text with too
/// few of them, such as a form or a table, stays unidentified.
fn reads_as_english(text: &str) -> bool {
    let (mut words, mut common) = (0, 0);
    for word in text.split(|c: char| !c.is_alphabetic()).filter(|word| !word.is_empty()) {
        words += 1;
        let marker = ["the", "and", "that", "this", "with", "which", "from", "are"];
        common += usize::from(marker.iter().any(|m| word.eq_ignore_ascii_case(m)));
    }
    common >= 3 && common * 100 >= words * 8
}

/// The installed recognizer that suits `script` best, the user's preferred one
/// winning a tie, else none: a wrong recognizer produces plausible garbage.
pub fn choose_language<'a>(script: Script, preferred: Option<&'a str>, installed: &'a [String]) -> Option<&'a str> {
    preferred
        .into_iter()
        .chain(installed.iter().map(String::as_str))
        .filter_map(|tag| Some((script.rank(tag)?, tag)))
        .min_by_key(|&(rank, _)| rank)
        .map(|(_, tag)| tag)
}

#[cfg(test)]
pub(crate) mod tests {
    use super::*;
    use lopdf::{Object, Stream, dictionary};

    pub(crate) enum Sample {
        Text(&'static [&'static str]),
        Image,
        Blank,
    }

    /// A synthetic PDF with one page per sample.
    pub(crate) fn pdf(samples: &[Sample]) -> Vec<u8> {
        let mut document = Document::with_version("1.5");
        let pages_id = document.new_object_id();
        let font = document.add_object(dictionary! {
            "Type" => "Font", "Subtype" => "Type1", "BaseFont" => "Helvetica",
            "Encoding" => "WinAnsiEncoding",
        });
        let image = document.add_object(Stream::new(
            dictionary! {
                "Type" => "XObject", "Subtype" => "Image", "Width" => 8, "Height" => 8,
                "ColorSpace" => "DeviceGray", "BitsPerComponent" => 8,
            },
            vec![255; 64],
        ));
        let text = document.add_object(dictionary! { "Font" => dictionary! { "F1" => font } });
        let picture = document.add_object(dictionary! { "XObject" => dictionary! { "Im1" => image } });
        let mut kids: Vec<Object> = Vec::new();
        for sample in samples {
            let content = match sample {
                Sample::Text(lines) => lines
                    .iter()
                    .enumerate()
                    .map(|(row, line)| format!("BT /F1 11 Tf 40 {} Td ({line}) Tj ET\n", 760 - 18 * row))
                    .collect::<String>(),
                Sample::Image => "q 612 0 0 792 0 0 cm /Im1 Do Q".to_owned(),
                Sample::Blank => String::new(),
            };
            let content = document.add_object(Stream::new(dictionary! {}, content.into_bytes()));
            let page = document.add_object(dictionary! {
                "Type" => "Page", "Parent" => pages_id, "Contents" => content,
                "Resources" => if matches!(sample, Sample::Image) { picture } else { text },
                "MediaBox" => vec![0.into(), 0.into(), 612.into(), 792.into()],
            });
            kids.push(page.into());
        }
        let count = kids.len() as i64;
        document.objects.insert(
            pages_id,
            Object::Dictionary(dictionary! { "Type" => "Pages", "Kids" => kids, "Count" => count }),
        );
        let catalog = document.add_object(dictionary! { "Type" => "Catalog", "Pages" => pages_id });
        document.trailer.set("Root", catalog);
        let mut bytes = Vec::new();
        document.save_to(&mut bytes).expect("sample PDF");
        bytes
    }

    pub(crate) const PROSE: &[&str] = &[
        "The quarterly report describes how the team improved the import pipeline.",
        "Every page of this sample holds ordinary selectable text in English.",
        "Reliable text layers should be converted without any recognition step.",
    ];

    /// Regression for the vendored pdf-inspector patch: without it, spaced dot
    /// leaders mark the page as garbled and AnyDoc asks for OCR.
    #[test]
    fn spaced_dot_leaders_are_not_garbled_text() {
        let leader: &'static str = Box::leak(format!("Name: {}", ". ".repeat(80)).into_boxed_str());
        let lines: &'static [&'static str] = Box::leak(Box::new([PROSE[0], leader, "Signature of the invigilator"]));
        let bytes = pdf(&[Sample::Text(lines)]);
        let markdown = anydoc::to_markdown_bytes(&bytes, anydoc::Format::Pdf)
            .expect("vendored pdf-inspector patch is missing: see dev-docs/BUNDLED_TOOLS.md");
        assert!(markdown.contains("Signature of the invigilator"), "{markdown}");
        assert!(matches!(plan(&bytes), Plan::Text(_)));
    }

    #[test]
    fn text_layer_and_blank_pages_need_no_ocr() {
        let bytes = pdf(&[Sample::Text(PROSE), Sample::Blank, Sample::Text(PROSE)]);
        assert_eq!(blank_pages(&bytes), HashSet::from([1]));
        assert!(matches!(plan(&bytes), Plan::Text(_)));
    }

    #[test]
    fn an_image_page_among_text_pages_is_not_dropped() {
        let bytes = pdf(&[Sample::Text(PROSE), Sample::Image, Sample::Text(PROSE)]);
        let Plan::Mixed { pages, blank } = plan(&bytes) else {
            panic!("the image page was not detected");
        };
        assert!(blank.is_empty());
        assert_eq!(pages.iter().map(|p| p.needs_ocr).collect::<Vec<_>>(), [false, true, false]);
    }

    #[test]
    fn script_is_detected_from_native_text() {
        for (text, script) in [
            ("Plain English prose without any special letters at all.", Script::Latin),
            ("The results of the test are listed with the date and the name.", Script::English),
            ("Le rapport décrit comment l'équipe a amélioré la qualité des données.", Script::Latin),
            ("Het verslag beschrijft hoe het team de invoer van bestanden verbeterde.", Script::Latin),
            ("Ein Grundsatz über die Qualität der Prüfung für Schüler.", Script::Latin),
            ("Tiếng Việt có nhiều dấu thanh điệu, được dùng ở khắp nơi.", Script::Vietnamese),
            ("Это обычный текст на русском языке для проверки.", Script::Cyrillic),
            ("これは言語の判定を確認するための日本語の文章です。", Script::Japanese),
            ("这是一段用于检查语言识别结果的中文文本内容和说明。", Script::Chinese),
            ("Page 1", Script::Unknown),
        ] {
            assert_eq!(Script::detect(text), script, "{text}");
        }
    }

    #[test]
    fn languages_sharing_a_script_are_not_interchangeable() {
        let installed: Vec<String> = ["ja", "de-DE", "vi-VN", "en-GB"].map(String::from).to_vec();
        // The document's language beats the user's own.
        assert_eq!(choose_language(Script::English, Some("vi-VN"), &installed), Some("en-GB"));
        assert_eq!(choose_language(Script::Vietnamese, Some("en-GB"), &installed), Some("vi-VN"));
        assert_eq!(choose_language(Script::Latin, Some("ja"), &installed), Some("de-DE"));
        assert!(Script::English.identifies("en-GB") && Script::Vietnamese.identifies("vi-VN"));

        // What can only be a guess is reported as one.
        let german = vec!["de-DE".to_owned()];
        assert_eq!(choose_language(Script::English, None, &german), Some("de-DE"));
        assert!(!Script::English.identifies("de-DE"));
        assert!(!Script::Latin.identifies("en-US"));
        assert!(!Script::Cyrillic.identifies("ru"));
        assert!(!Script::Unknown.identifies("en-US"));
    }

    #[test]
    fn an_unsuitable_ocr_language_is_never_chosen() {
        let english = vec!["en-US".to_owned()];
        assert_eq!(choose_language(Script::Vietnamese, Some("en-US"), &english), None);
        assert_eq!(choose_language(Script::Cyrillic, Some("en-US"), &english), None);
        assert_eq!(choose_language(Script::Latin, Some("en-US"), &english), Some("en-US"));
        assert_eq!(choose_language(Script::Unknown, Some("en-US"), &english), Some("en-US"));
        assert_eq!(choose_language(Script::Latin, None, &[]), None);

        let both = vec!["en-US".to_owned(), "ru".to_owned()];
        assert_eq!(choose_language(Script::Cyrillic, Some("en-US"), &both), Some("ru"));
        assert_eq!(choose_language(Script::Latin, Some("ru"), &both), Some("en-US"));
        assert_eq!(choose_language(Script::English, Some("ru"), &both), Some("en-US"));
    }
}
