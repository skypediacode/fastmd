//! OCR for the PDF pages AnyDoc cannot read, using only components that ship
//! with Windows: `Windows.Data.Pdf` renders a page, `Windows.Media.Ocr` reads
//! it. Neither needs package identity, so the Store and Portable builds share
//! this path.

use std::collections::HashSet;

use crate::layout::{self, Line, Page, Rect, Word};
use crate::pdf::{self, Script};
use pdf_inspector::{OCR_REASON_SUSPECTED_GARBLED_TEXT, PageMarkdown, PdfOptions};
use windows::Data::Pdf::{PdfDocument, PdfPageRenderOptions};
use windows::Globalization::Language;
use windows::Graphics::Imaging::{BitmapAlphaMode, BitmapDecoder, BitmapEncoder, BitmapPixelFormat};
use windows::Media::Ocr::{OcrEngine, OcrResult};
use windows::Storage::Streams::{DataWriter, InMemoryRandomAccessStream};
use windows::core::{HSTRING, Result};

/// `PdfPage::Size` is in 1/96 inch units.
const SIZE_UNITS_PER_INCH: f64 = 96.0;
/// Enough for small body text; more costs memory and time without better text.
const RENDER_DPI: f64 = 300.0;

pub struct Output {
    pub markdown: String,
    pub ocr_pages: usize,
    pub language: String,
    /// Nothing in the document showed its language, so `language` is the
    /// user's own and may not be the document's.
    pub language_guessed: bool,
    /// Pages not fully read, each marked in `markdown`.
    pub skipped_pages: usize,
    /// What was missing when pages were skipped for lack of a recognizer.
    pub missing_language: &'static str,
}

pub struct Failure {
    pub code: &'static str,
    pub message: String,
}

impl Failure {
    fn new(code: &'static str, message: impl Into<String>) -> Self {
        Failure { code, message: message.into() }
    }
}

/// Converts a PDF with pages AnyDoc cannot read. Every page comes from one
/// source, text extraction or OCR; a page neither can read is marked, never
/// dropped. `progress` gets (done, total) before each page that is recognized.
pub fn convert(
    bytes: &[u8],
    extracted: Vec<PageMarkdown>,
    blank: &HashSet<u32>,
    mut progress: impl FnMut(usize, usize),
) -> std::result::Result<Output, Failure> {
    let native: String = extracted
        .iter()
        .filter(|page| !page.needs_ocr)
        .map(|page| page.markdown.as_str())
        .collect();
    let unread = |page: &PageMarkdown| page.needs_ocr && !blank.contains(&page.page);
    let total = extracted.iter().filter(|page| unread(page)).count();
    let script = Script::detect(&native);
    let (engine, language) = match create_engine(script) {
        Ok(Some((engine, tag))) => (Some(engine), tag),
        // With text to keep, the document is still worth importing.
        _ if !native.trim().is_empty() => (None, String::new()),
        Ok(None) => return Err(Failure::new("ocrUnavailable", "no OCR language is installed")),
        Err(e) => return Err(Failure::new("ocrUnavailable", e.to_string())),
    };
    let primary = language.split('-').next().unwrap_or_default();
    let right_to_left = matches!(primary, "ar" | "he" | "fa" | "ur");

    let mut scans = Vec::new();
    if let Some(engine) = engine.as_ref().filter(|_| total > 0) {
        let document = open_pdf(bytes)
            .map_err(|e| Failure::new("ocrFailed", format!("Windows could not open the PDF: {e}")))?;
        let density = render_density(&document).unwrap_or(1.0);
        for page in extracted.iter().filter(|page| unread(page)) {
            progress(scans.len(), total);
            let scan = recognize(engine, &document, page.page, density).map_err(|e| {
                Failure::new("ocrFailed", format!("Text recognition failed on page {}: {e}", page.page + 1))
            })?;
            scans.push(scan);
        }
    }

    // Laid out together, so heading sizes are judged against the document's
    // body text instead of whatever happens to share the page.
    let mut recognized = layout::to_markdown(&scans, right_to_left).into_iter();
    let (mut parts, mut ocr_pages, mut skipped_pages) = (Vec::new(), 0, 0);
    let mut readable = false;
    for page in &extracted {
        let markdown = if !page.needs_ocr {
            let text = page.markdown.trim().to_owned();
            readable |= !text.is_empty();
            text
        } else if blank.contains(&page.page) {
            String::new()
        } else {
            let text = recognized.next().unwrap_or_default().trim().to_owned();
            if text.is_empty() {
                skipped_pages += 1;
                let why = if engine.is_some() {
                    "No text could be recognized on it.".to_owned()
                } else {
                    format!("Windows has no text recognition (OCR) installed for {}.", script.name())
                };
                let marker = format!("> **Page {} was not fully read.** {why}", page.page + 1);
                match unrecognized_page_text(bytes, page) {
                    Some(kept) => format!("{marker}\n\n{kept}"),
                    None => marker,
                }
            } else {
                ocr_pages += 1;
                readable = true;
                text
            }
        };
        if !markdown.is_empty() {
            parts.push(markdown);
        }
    }
    if !readable {
        return Err(Failure::new("ocrNoText", "no text was recognized"));
    }
    Ok(Output {
        markdown: parts.join("\n\n") + "\n",
        ocr_pages,
        language_guessed: ocr_pages > 0 && script == Script::Unknown,
        language,
        skipped_pages,
        missing_language: if engine.is_none() && skipped_pages > 0 { script.name() } else { "" },
    })
}

/// Whatever text layer a page has that OCR could not replace, unless that
/// layer is itself the garbage.
fn unrecognized_page_text(bytes: &[u8], page: &PageMarkdown) -> Option<String> {
    if page.ocr_reason.as_deref() == Some(OCR_REASON_SUSPECTED_GARBLED_TEXT) {
        return None;
    }
    let options = PdfOptions::new().pages([page.page + 1]);
    let result = pdf_inspector::process_pdf_mem_with_options(bytes, options).ok()?;
    if result.has_encoding_issues {
        return None;
    }
    result.markdown.map(|m| m.trim().to_owned()).filter(|m| !m.is_empty())
}

/// An engine that can read `script`, and its language tag.
fn create_engine(script: Script) -> Result<Option<(OcrEngine, String)>> {
    let preferred = OcrEngine::TryCreateFromUserProfileLanguages()
        .and_then(|engine| engine.RecognizerLanguage()?.LanguageTag())
        .ok()
        .map(|tag| tag.to_string());
    let mut installed = Vec::new();
    for language in OcrEngine::AvailableRecognizerLanguages()? {
        installed.push(language.LanguageTag()?.to_string());
    }
    let Some(tag) = pdf::choose_language(script, preferred.as_deref(), &installed) else {
        return Ok(None);
    };
    let engine = OcrEngine::TryCreateFromLanguage(&Language::CreateLanguage(&HSTRING::from(tag))?)?;
    Ok(Some((engine, tag.to_owned())))
}

fn open_pdf(bytes: &[u8]) -> Result<PdfDocument> {
    let stream = InMemoryRandomAccessStream::new()?;
    let writer = DataWriter::CreateDataWriter(&stream)?;
    writer.WriteBytes(bytes)?;
    writer.StoreAsync()?.join()?;
    writer.DetachStream()?;
    stream.Seek(0)?;
    PdfDocument::LoadFromStreamAsync(&stream)?.join()
}

/// Windows multiplies every requested render size by a factor taken from the
/// display scale (1.4 on a 150% display), and reports it nowhere. A tiny render
/// measures it, so pages come out at the intended resolution on any machine.
fn render_density(document: &PdfDocument) -> Result<f64> {
    const PROBE: u32 = 100;
    let image = BitmapDecoder::CreateAsync(&render(document, 0, PROBE, PROBE)?)?.join()?;
    Ok(f64::from(image.PixelWidth()?) / f64::from(PROBE))
}

fn render(document: &PdfDocument, index: u32, width: u32, height: u32) -> Result<InMemoryRandomAccessStream> {
    let options = PdfPageRenderOptions::new()?;
    options.SetDestinationWidth(width.max(1))?;
    options.SetDestinationHeight(height.max(1))?;
    // The default is PNG, whose compression is wasted on a stream read once.
    options.SetBitmapEncoderId(BitmapEncoder::BmpEncoderId()?)?;
    let stream = InMemoryRandomAccessStream::new()?;
    document.GetPage(index)?.RenderWithOptionsToStreamAsync(&stream, &options)?.join()?;
    Ok(stream)
}

fn recognize(engine: &OcrEngine, document: &PdfDocument, index: u32, density: f64) -> Result<Page> {
    let size = document.GetPage(index)?.Size()?;
    let (width, height) = (f64::from(size.Width), f64::from(size.Height));
    let limit = f64::from(OcrEngine::MaxImageDimension()?);
    let scale = (RENDER_DPI / SIZE_UNITS_PER_INCH).min(limit / width.max(height).max(1.0)) / density;

    let stream = render(document, index, (width * scale) as u32, (height * scale) as u32)?;
    let bitmap = BitmapDecoder::CreateAsync(&stream)?
        .join()?
        .GetSoftwareBitmapConvertedAsync(BitmapPixelFormat::Bgra8, BitmapAlphaMode::Premultiplied)?
        .join()?;
    drop(stream);
    let result = engine.RecognizeAsync(&bitmap)?.join()?;

    // Back to page units, so pages rendered at different scales compare.
    let unit = width / f64::from(bitmap.PixelWidth()?);
    let lines = read_lines(&result, unit)?;
    Ok(Page { height, lines })
}

/// Boxes of a skewed scan already come back straightened, so rows are level
/// without applying `OcrResult::TextAngle`.
fn read_lines(result: &OcrResult, unit: f64) -> Result<Vec<Line>> {
    let mut lines = Vec::new();
    for line in result.Lines()? {
        let mut words = Vec::new();
        for word in line.Words()? {
            let text = word.Text()?.to_string();
            if text.trim().is_empty() {
                continue;
            }
            let r = word.BoundingRect()?;
            let (x, y) = (f64::from(r.X), f64::from(r.Y));
            words.push(Word {
                text,
                rect: Rect {
                    x0: x * unit,
                    y0: y * unit,
                    x1: (x + f64::from(r.Width)) * unit,
                    y1: (y + f64::from(r.Height)) * unit,
                },
            });
        }
        if !words.is_empty() {
            lines.push(Line { words });
        }
    }
    Ok(lines)
}
