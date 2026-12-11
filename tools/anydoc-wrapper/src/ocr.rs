//! OCR for the PDF pages AnyDoc cannot read, using only components that ship
//! with Windows: `Windows.Data.Pdf` renders a page, `Windows.Media.Ocr` reads
//! it. Neither needs package identity, so the Store and Portable builds share
//! this path.

use crate::layout::{self, Line, Page, Rect, Word};
use windows::Data::Pdf::{PdfDocument, PdfPageRenderOptions};
use windows::Graphics::Imaging::{BitmapAlphaMode, BitmapDecoder, BitmapEncoder, BitmapPixelFormat};
use windows::Media::Ocr::{OcrEngine, OcrResult};
use windows::Storage::Streams::{DataWriter, InMemoryRandomAccessStream};
use windows::core::Result;

/// `PdfPage::Size` is in 1/96 inch units.
const SIZE_UNITS_PER_INCH: f64 = 96.0;
/// Enough for small body text; more costs memory and time without better text.
const RENDER_DPI: f64 = 300.0;

pub struct Output {
    pub markdown: String,
    pub ocr_pages: usize,
    pub language: String,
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

/// Converts a PDF that AnyDoc rejected with `NeedsOcr`. Every page comes from
/// exactly one source, text extraction or OCR. `progress` gets (done, total)
/// before each page that is recognized.
pub fn convert(
    bytes: &[u8],
    mut progress: impl FnMut(usize, usize),
) -> std::result::Result<Output, Failure> {
    let extracted = pdf_inspector::extract_pages_markdown_mem(bytes, None)
        .map_err(|e| Failure::new("malformed", e.to_string()))?
        .pages;
    let engine = create_engine()?;
    let recognizer = engine.RecognizerLanguage().ok();
    let language = recognizer
        .as_ref()
        .and_then(|l| l.LanguageTag().ok())
        .map(|tag| tag.to_string())
        .unwrap_or_default();
    let primary = language.split('-').next().unwrap_or_default();
    let right_to_left = matches!(primary, "ar" | "he" | "fa" | "ur");

    let document = open_pdf(bytes)
        .map_err(|e| Failure::new("ocrFailed", format!("Windows could not open the PDF: {e}")))?;

    let total = extracted.iter().filter(|page| page.needs_ocr).count();
    let density = render_density(&document).unwrap_or(1.0);
    let mut scans = Vec::with_capacity(total);
    for page in extracted.iter().filter(|page| page.needs_ocr) {
        progress(scans.len(), total);
        let scan = recognize(&engine, &document, page.page, density).map_err(|e| {
            Failure::new("ocrFailed", format!("Text recognition failed on page {}: {e}", page.page + 1))
        })?;
        scans.push(scan);
    }

    // Laid out together, so heading sizes are judged against the document's
    // body text instead of whatever happens to share the page.
    let mut recognized = layout::to_markdown(&scans, right_to_left).into_iter();
    let parts: Vec<String> = extracted
        .into_iter()
        .map(|page| {
            if page.needs_ocr { recognized.next().unwrap_or_default() } else { page.markdown }
        })
        .map(|markdown| markdown.trim().to_owned())
        .filter(|markdown| !markdown.is_empty())
        .collect();
    if parts.is_empty() {
        return Err(Failure::new("ocrNoText", "no text was recognized"));
    }
    Ok(Output { markdown: parts.join("\n\n") + "\n", ocr_pages: total, language })
}

/// The user's preferred language that has an OCR recognizer, otherwise any
/// installed recognizer: it still reads a shared alphabet.
fn create_engine() -> std::result::Result<OcrEngine, Failure> {
    OcrEngine::TryCreateFromUserProfileLanguages()
        .or_else(|_| {
            let language = OcrEngine::AvailableRecognizerLanguages()?.GetAt(0)?;
            OcrEngine::TryCreateFromLanguage(&language)
        })
        .map_err(|e| Failure::new("ocrUnavailable", e.to_string()))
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
