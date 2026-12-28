// Prints what AnyDoc 0.2.5 sees: the detector verdict and the per-page OCR flags.
fn main() {
    let path = std::env::args().nth(1).expect("usage: pdfprobe <pdf>");
    let bytes = std::fs::read(path).expect("read");
    // Second argument: write the whole-document Markdown that AnyDoc discards.
    if let Some(out) = std::env::args().nth(2) {
        let doc = pdf_inspector::process_pdf_mem(&bytes).expect("process");
        std::fs::write(out, doc.markdown.unwrap_or_default()).expect("write");
        return;
    }
    garbage_items(&bytes);
    let doc = pdf_inspector::process_pdf_mem(&bytes).expect("process");
    println!("type={:?} pages={}", doc.pdf_type, doc.page_count);
    println!("detector_flags(1-based)={:?}", doc.pages_needing_ocr);
    println!("detector_reasons={:?}", doc.ocr_reasons_by_page);
    println!("has_encoding_issues={}", doc.has_encoding_issues);
    // Same second pass as anydoc/src/formats/pdf.rs.
    let flagged: Vec<u32> = doc.pages_needing_ocr.iter().map(|p| p - 1).collect();
    let all = pdf_inspector::extract_pages_markdown_mem(&bytes, None).expect("pages");
    let second = pdf_inspector::extract_pages_markdown_mem(&bytes, Some(&flagged)).expect("flagged");
    println!("second_pass_needs_ocr(1-based)={:?}", second.pages_needing_ocr);
    println!("all_pages_needs_ocr(1-based)={:?}", all.pages_needing_ocr);
    for p in &all.pages {
        println!("page {:2} needs_ocr={} reason={:?} chars={}",
                 p.page + 1, p.needs_ocr, p.ocr_reason, p.markdown.chars().count());
    }
}

// Mirrors the two counts in pdf-inspector's private `is_garbage_text`, per text item.
fn garbage_items(bytes: &[u8]) {
    for item in pdf_inspector::extractor::extract_text_with_positions_mem(bytes).expect("items") {
        let visible: Vec<char> = item.text.chars()
            .filter(|c| !c.is_whitespace() && !matches!(c, '#' | '*' | '|' | '-'))
            .collect();
        let alnum = visible.iter().filter(|c| c.is_alphanumeric()).count();
        if visible.len() >= 50 && alnum * 2 < visible.len() {
            println!("page {} item: {} visible, {} alphanumeric: {:.60}",
                     item.page, visible.len(), alnum, item.text);
        }
    }
    let doc = pdf_inspector::process_pdf_mem(bytes).expect("process");
    let md = doc.markdown.unwrap_or_default();
    println!("whole-document markdown: {} chars", md.chars().count());
    println!("{}", md.chars().take(700).collect::<String>());
}
