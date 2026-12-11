//! Turns recognized words and their positions into Markdown.
//!
//! Deliberately conservative: plain paragraphs in the right order beat guessed
//! structure, so a heading, list or table needs clear geometric evidence and
//! anything doubtful stays text. Distances are compared with line height
//! (`h`), never absolute, so the rules hold for any font size.

#[derive(Debug, Clone, Copy)]
pub struct Rect {
    pub x0: f64,
    pub y0: f64,
    pub x1: f64,
    pub y1: f64,
}

impl Rect {
    fn height(&self) -> f64 {
        self.y1 - self.y0
    }
    fn center_y(&self) -> f64 {
        (self.y0 + self.y1) / 2.0
    }
    fn union(&self, o: &Rect) -> Rect {
        Rect { x0: self.x0.min(o.x0), y0: self.y0.min(o.y0), x1: self.x1.max(o.x1), y1: self.y1.max(o.y1) }
    }
    fn same_row(&self, o: &Rect) -> bool {
        let overlap = self.y1.min(o.y1) - self.y0.max(o.y0);
        overlap > 0.5 * self.height().min(o.height())
    }
}

#[derive(Debug, Clone)]
pub struct Word {
    pub text: String,
    pub rect: Rect,
}

#[derive(Debug)]
pub struct Line {
    pub words: Vec<Word>,
}

#[derive(Debug)]
pub struct Page {
    pub height: f64,
    pub lines: Vec<Line>,
}

/// A run of words with no column-sized gap inside it.
#[derive(Debug, Clone)]
struct Segment {
    words: Vec<Word>,
    rect: Rect,
}

impl Segment {
    fn new(words: Vec<Word>) -> Option<Segment> {
        let rect = words.iter().map(|w| w.rect).reduce(|a, b| a.union(&b))?;
        Some(Segment { words, rect })
    }
    fn text(&self) -> String {
        join_words(&self.words)
    }
    fn is_marker(&self) -> bool {
        self.words.len() == 1 && marker(&self.words[0].text).is_some()
    }
}

type Row = Vec<Segment>;

enum Block {
    Paragraph(String),
    ListItem(String),
}

const COLUMN_GAP: f64 = 2.0;
const MARKER_GAP: f64 = 5.0;
/// The widest space justification plausibly puts between two words.
const JUSTIFIED_GAP: f64 = 3.0;

/// One Markdown string per page.
pub fn to_markdown(pages: &[Page], right_to_left: bool) -> Vec<String> {
    let body = body_height(pages);
    pages.iter().map(|page| page_markdown(page, body, right_to_left)).collect()
}

/// The text height most characters use, or `None` when there is too little
/// text to tell what is ordinary.
fn body_height(pages: &[Page]) -> Option<f64> {
    let mut heights: Vec<(f64, usize)> = pages
        .iter()
        .flat_map(|page| &page.lines)
        .map(|line| {
            let height = line.words.iter().map(|w| w.rect.height()).fold(0.0, f64::max);
            (height, line.words.iter().map(|w| w.text.chars().count()).sum())
        })
        .collect();
    if heights.len() < 4 {
        return None;
    }
    heights.sort_by(|a, b| a.0.total_cmp(&b.0));
    let half = heights.iter().map(|h| h.1).sum::<usize>() / 2;
    let mut seen = 0;
    heights
        .iter()
        .find(|h| {
            seen += h.1;
            seen > half
        })
        .map(|h| h.0)
}

fn page_markdown(page: &Page, body: Option<f64>, right_to_left: bool) -> String {
    let mut blocks = Vec::new();
    let mut segments: Vec<Segment> = if right_to_left {
        // Splitting and ordering by x would reverse the line; trust the engine.
        page.lines.iter().filter_map(|line| Segment::new(line.words.clone())).collect()
    } else {
        merge_segments(page.lines.iter().flat_map(split_line).collect())
    };
    segments.retain(|segment| !is_page_number(segment, page.height));
    if right_to_left {
        let rows: Vec<Row> = segments.into_iter().map(|s| vec![s]).collect();
        paragraphs(&rows, body, &mut blocks);
    } else {
        region(segments, body, &mut blocks);
    }

    let mut out = String::new();
    let mut previous_was_item = false;
    for block in blocks {
        let (text, is_item) = match block {
            Block::Paragraph(text) => (text, false),
            Block::ListItem(text) => (text, true),
        };
        if !out.is_empty() {
            out.push_str(if is_item && previous_was_item { "\n" } else { "\n\n" });
        }
        out.push_str(&text);
        previous_was_item = is_item;
    }
    out
}

/// A lone number (or "Page N") in the page margin, which AnyDoc drops from
/// text pages too.
fn is_page_number(segment: &Segment, page_height: f64) -> bool {
    let y = segment.rect.center_y();
    if y > page_height * 0.07 && y < page_height * 0.93 {
        return false;
    }
    let text = segment.text().to_lowercase();
    let number = text.trim_matches(|c: char| c.is_whitespace() || matches!(c, '-' | '–' | '—'));
    let number = number.strip_prefix("page ").unwrap_or(number);
    !number.is_empty() && number.len() <= 4 && number.bytes().all(|b| b.is_ascii_digit())
}

// --- Segments and reading order ---------------------------------------------

fn split_line(line: &Line) -> Vec<Segment> {
    let mut words = line.words.clone();
    words.sort_by(|a, b| a.rect.x0.total_cmp(&b.rect.x0));
    let h = words.iter().map(|w| w.rect.height()).fold(0.0, f64::max);
    let mut segments = Vec::new();
    let mut current: Vec<Word> = Vec::new();
    for word in words {
        if let Some(last) = current.last() {
            let lone_marker = current.len() == 1 && marker(&last.text).is_some();
            let allowed = if lone_marker { MARKER_GAP } else { COLUMN_GAP };
            if word.rect.x0 - last.rect.x1 > allowed * h {
                segments.extend(Segment::new(std::mem::take(&mut current)));
            }
        }
        current.push(word);
    }
    segments.extend(Segment::new(current));
    segments
}

/// Rejoins pieces of one line that the engine reported as separate lines,
/// most often a list marker and its text.
fn merge_segments(mut segments: Vec<Segment>) -> Vec<Segment> {
    segments.sort_by(|a, b| a.rect.x0.total_cmp(&b.rect.x0));
    let mut merged: Vec<Segment> = Vec::new();
    for segment in segments {
        let target = merged.iter_mut().rev().find(|left| {
            let gap = segment.rect.x0 - left.rect.x1;
            let h = left.rect.height().max(segment.rect.height());
            let allowed = if left.is_marker() { MARKER_GAP } else { 1.0 };
            left.rect.same_row(&segment.rect) && gap > -0.5 * h && gap < allowed * h
        });
        match target {
            Some(left) => {
                left.rect = left.rect.union(&segment.rect);
                left.words.extend(segment.words);
            }
            None => merged.push(segment),
        }
    }
    merged
}

fn rows(mut segments: Vec<Segment>) -> Vec<Row> {
    segments.sort_by(|a, b| a.rect.center_y().total_cmp(&b.rect.center_y()));
    let mut rows: Vec<Row> = Vec::new();
    for segment in segments {
        match rows.last_mut() {
            Some(row) if row[0].rect.same_row(&segment.rect) => row.push(segment),
            _ => rows.push(vec![segment]),
        }
    }
    for row in &mut rows {
        row.sort_by(|a, b| a.rect.x0.total_cmp(&b.rect.x0));
    }
    rows
}

fn row_rect(row: &Row) -> Rect {
    row.iter().skip(1).fold(row[0].rect, |rect, s| rect.union(&s.rect))
}

fn row_gap(above: &Row, below: &Row) -> f64 {
    row_rect(below).y0 - row_rect(above).y1
}

fn row_height(row: &Row) -> f64 {
    row.iter().map(|s| s.rect.height()).fold(0.0, f64::max)
}

/// Emits the segments of one page area in reading order.
fn region(segments: Vec<Segment>, body: Option<f64>, out: &mut Vec<Block>) {
    let mut rows = rows(segments);
    let mut tables = Vec::new();
    let mut i = 0;
    while i < rows.len() {
        let end = table_end(&rows, i);
        if end > i {
            tables.push((i, end));
            i = end;
        } else {
            i += 1;
        }
    }

    if let Some((start, end, gutter)) = find_columns(&rows, &tables) {
        let below = rows.split_off(end);
        let columns = rows.split_off(start);
        let (left, right) = columns.into_iter().flatten().partition(|s| s.rect.x1 <= gutter);
        region(rows.into_iter().flatten().collect(), body, out);
        region(left, body, out);
        region(right, body, out);
        region(below.into_iter().flatten().collect(), body, out);
        return;
    }

    let mut next = 0;
    for (start, end) in tables {
        paragraphs(&rows[next..start], body, out);
        out.push(Block::Paragraph(table_markdown(&rows[start..end])));
        next = end;
    }
    paragraphs(&rows[next..], body, out);
}

/// Finds side-by-side text: consecutive rows that all leave the same vertical
/// strip empty, with at least three lines of prose on each side of it.
/// Returns the row range and the x position that divides it.
fn find_columns(rows: &[Row], tables: &[(usize, usize)]) -> Option<(usize, usize, f64)> {
    let in_table = |i: usize| tables.iter().any(|&(start, end)| i >= start && i < end);
    let mut best: Option<(usize, usize, f64)> = None;
    for seed in (0..rows.len()).filter(|&i| !in_table(i)) {
        for pair in rows[seed].windows(2) {
            let h = row_height(&rows[seed]);
            let mut gutter = (pair[0].rect.x1, pair[1].rect.x0);
            let mut accept = |row: &Row| {
                let middle = (gutter.0 + gutter.1) / 2.0;
                let mut next = gutter;
                for s in row {
                    if s.rect.x1 <= middle {
                        next.0 = next.0.max(s.rect.x1);
                    } else if s.rect.x0 >= middle {
                        next.1 = next.1.min(s.rect.x0);
                    } else {
                        return false;
                    }
                }
                let wide_enough = next.1 - next.0 >= 0.8 * h;
                if wide_enough {
                    gutter = next;
                }
                wide_enough
            };
            let mut end = seed;
            while end < rows.len()
                && !in_table(end)
                && (end == seed || row_gap(&rows[end - 1], &rows[end]) < 2.5 * h)
                && accept(&rows[end])
            {
                end += 1;
            }
            let mut start = seed;
            while start > 0
                && !in_table(start - 1)
                && row_gap(&rows[start - 1], &rows[start]) < 1.5 * h
                && accept(&rows[start - 1])
            {
                start -= 1;
            }
            let middle = (gutter.0 + gutter.1) / 2.0;
            let is_prose = |left: bool| {
                let side: Vec<usize> = rows[start..end]
                    .iter()
                    .flatten()
                    .filter(|s| (s.rect.x1 <= middle) == left)
                    .map(|s| s.words.len())
                    .collect();
                side.len() >= 3 && side.iter().sum::<usize>() as f64 / side.len() as f64 > 2.5
            };
            if end > start
                && best.is_none_or(|(s, e, _)| end - start > e - s)
                && is_prose(true)
                && is_prose(false)
            {
                best = Some((start, end, middle));
            }
        }
    }
    best
}

// --- Tables -----------------------------------------------------------------

/// End of the table starting at row `start`, or `start` when there is none: at
/// least three rows with the same number of short cells, in aligned columns.
fn table_end(rows: &[Row], start: usize) -> usize {
    let cells = rows[start].len();
    if cells < 2 {
        return start;
    }
    let spread = |values: &[f64]| {
        values.iter().copied().fold(f64::MIN, f64::max) - values.iter().copied().fold(f64::MAX, f64::min)
    };
    let aligned = |end: usize| {
        let h = row_height(&rows[start]);
        let column = |c: usize, edge: fn(&Rect) -> f64| -> Vec<f64> {
            rows[start..end].iter().map(|row| edge(&row[c].rect)).collect()
        };
        (0..cells).all(|c| {
            let left = spread(&column(c, |r| r.x0));
            let right = spread(&column(c, |r| r.x1));
            let center = spread(&column(c, |r| (r.x0 + r.x1) / 2.0));
            left.min(right).min(center) <= 1.5 * h
        }) && (1..cells).all(|c| {
            let left_edge = column(c - 1, |r| r.x1).into_iter().fold(f64::MIN, f64::max);
            let right_edge = column(c, |r| r.x0).into_iter().fold(f64::MAX, f64::min);
            right_edge - left_edge >= 0.5 * h
        })
    };
    let mut end = start + 1;
    while end < rows.len()
        && rows[end].len() == cells
        && row_gap(&rows[end - 1], &rows[end]) < 3.0 * row_height(&rows[end])
        && aligned(end + 1)
    {
        end += 1;
    }
    let words: usize = rows[start..end].iter().flatten().map(|s| s.words.len()).sum();
    let average = words as f64 / ((end - start) * cells) as f64;
    let is_list = rows[start..end].iter().all(|row| marker(&row[0].words[0].text).is_some());
    if end - start >= 3 && average <= 3.5 && !is_list { end } else { start }
}

fn table_markdown(rows: &[Row]) -> String {
    let mut lines: Vec<String> = rows
        .iter()
        .map(|row| {
            let cells: Vec<String> =
                row.iter().map(|s| escape(&s.text()).replace('|', "\\|")).collect();
            format!("| {} |", cells.join(" | "))
        })
        .collect();
    lines.insert(1, format!("|{}", " --- |".repeat(rows[0].len())));
    lines.join("\n")
}

// --- Paragraphs, lists and headings -----------------------------------------

struct TextLine {
    words: Vec<Word>,
    rect: Rect,
    /// Pieces far apart that form neither columns nor a table: kept on its own.
    standalone: bool,
}

/// One open list level.
struct ListLevel {
    x: f64,
    /// Characters a nested item must be indented by in Markdown.
    width: usize,
    number: Option<u32>,
}

fn paragraphs(rows: &[Row], body: Option<f64>, out: &mut Vec<Block>) {
    let lines: Vec<TextLine> = rows
        .iter()
        .map(|row| TextLine {
            words: row.iter().flat_map(|s| s.words.clone()).collect(),
            rect: row_rect(row),
            standalone: row.windows(2).any(|pair| {
                pair[1].rect.x0 - pair[0].rect.x1 > JUSTIFIED_GAP * pair[0].rect.height()
            }),
        })
        .collect();

    let pitch = line_pitch(&lines);
    let starts_group = |i: usize| {
        let (above, below) = (&lines[i - 1], &lines[i]);
        let distance = below.rect.center_y() - above.rect.center_y();
        above.standalone
            || below.standalone
            || pitch.is_none_or(|pitch| distance > 1.4 * pitch)
            || sizes_differ(above.rect.height(), below.rect.height(), body)
    };

    let mut paragraph: Vec<&TextLine> = Vec::new();
    let mut list: Vec<ListLevel> = Vec::new();
    let mut in_item = false;
    let mut group_end = 0;
    let mut right = 0.0;
    for (i, line) in lines.iter().enumerate() {
        let new_group = i >= group_end;
        if new_group {
            group_end = (i + 1..lines.len()).find(|&j| starts_group(j)).unwrap_or(lines.len());
            right = lines[i..group_end].iter().map(|l| l.rect.x1).fold(f64::MIN, f64::max);
        }
        let h = line.rect.height();
        let previous =
            list.iter().rev().find(|l| (l.x - line.rect.x0).abs() <= h).and_then(|l| l.number);
        let item = list_marker(line, previous);
        let hanging = in_item && list.last().is_some_and(|l| line.rect.x0 > l.x + 0.5 * h);
        let starts = new_group
            || item.is_some()
            || (!hanging && i > 0 && ends_paragraph(&lines[i - 1], line, right));
        if starts {
            flush(&mut paragraph, &list, in_item, body, out);
            in_item = item.is_some();
            match item {
                Some(number) => {
                    while list.last().is_some_and(|l| l.x >= line.rect.x0 - h) {
                        list.pop();
                    }
                    let width = number.map_or(2, |n| n.to_string().len() + 2);
                    list.push(ListLevel { x: line.rect.x0, width, number });
                }
                None => list.clear(),
            }
        }
        paragraph.push(line);
    }
    flush(&mut paragraph, &list, in_item, body, out);
}

fn line_pitch(lines: &[TextLine]) -> Option<f64> {
    let mut pitches: Vec<f64> = lines
        .windows(2)
        .map(|pair| {
            let h = pair[0].rect.height().max(pair[1].rect.height());
            (pair[1].rect.center_y() - pair[0].rect.center_y(), h)
        })
        .filter(|(distance, h)| *distance < 2.5 * h)
        .map(|(distance, _)| distance)
        .collect();
    pitches.sort_by(f64::total_cmp);
    pitches.get(pitches.len() / 2).copied()
}

fn sizes_differ(a: f64, b: f64, body: Option<f64>) -> bool {
    let (small, large) = (a.min(b), a.max(b));
    large > 1.5 * small || body.is_some_and(|body| large >= 1.35 * body && small <= 1.15 * body)
}

/// Wrapped text only breaks where the next word no longer fits, so a line with
/// room to spare for it was ended on purpose. So was one before an indent.
fn ends_paragraph(above: &TextLine, below: &TextLine, right: f64) -> bool {
    let h = above.rect.height();
    let Some(first) = below.words.first() else { return false };
    let room = right - above.rect.x1;
    let indented = below.rect.x0 > above.rect.x0 + h && below.rect.x1 > right - 2.0 * h;
    room > first.rect.x1 - first.rect.x0 + 1.4 * h || indented
}

fn flush(
    paragraph: &mut Vec<&TextLine>,
    list: &[ListLevel],
    in_item: bool,
    body: Option<f64>,
    out: &mut Vec<Block>,
) {
    let lines = std::mem::take(paragraph);
    if lines.is_empty() {
        return;
    }
    if let (true, Some((item, parents))) = (in_item, list.split_last()) {
        let indent = " ".repeat(parents.iter().map(|l| l.width).sum());
        let marker = item.number.map_or("-".to_owned(), |n| format!("{n}."));
        out.push(Block::ListItem(format!("{indent}{marker} {}", escape(&join_lines(&lines, 1)))));
        return;
    }
    let text = join_lines(&lines, 0);
    out.push(Block::Paragraph(match heading_level(&lines, &text, body) {
        Some(level) => format!("{} {}", "#".repeat(level), escape(&text)),
        None => escape_start(escape(&text)),
    }));
}

fn heading_level(lines: &[&TextLine], text: &str, body: Option<f64>) -> Option<usize> {
    let height = lines.iter().map(|l| l.rect.height()).fold(f64::MAX, f64::min);
    let ratio = height / body?;
    let plausible = lines.len() <= 2
        && !lines.iter().any(|l| l.standalone)
        && text.split_whitespace().count() <= 14
        && text.chars().filter(|c| c.is_alphabetic()).count() >= 2
        && !text.ends_with(['.', ',', ';', ':']);
    match ratio {
        _ if !plausible => None,
        r if r >= 1.8 => Some(1),
        r if r >= 1.35 => Some(2),
        _ => None,
    }
}

/// `Some(None)` for a bullet, `Some(Some(n))` for a number, `None` otherwise.
fn marker(word: &str) -> Option<Option<u32>> {
    if matches!(word, "•" | "●" | "○" | "◦" | "▪" | "■" | "·" | "-" | "–" | "*") {
        return Some(None);
    }
    let digits = word.strip_suffix(['.', ')'])?;
    if digits.is_empty() || digits.len() > 3 || !digits.bytes().all(|b| b.is_ascii_digit()) {
        return None;
    }
    digits.parse().ok().map(Some)
}

/// A number only starts an item when it is 1 or follows the previous item, so
/// wrapped prose that happens to begin with "12." is left alone.
fn list_marker(line: &TextLine, previous: Option<u32>) -> Option<Option<u32>> {
    if line.words.len() < 2 || line.standalone {
        return None;
    }
    marker(&line.words[0].text)
        .filter(|number| number.is_none_or(|n| n == 1 || previous.is_some_and(|p| n == p + 1)))
}

// --- Text -------------------------------------------------------------------

fn is_cjk(c: char) -> bool {
    matches!(c as u32, 0x3000..=0x30FF | 0x3400..=0x4DBF | 0x4E00..=0x9FFF | 0xF900..=0xFAFF | 0xFF00..=0xFFEF)
}

fn append(text: &mut String, piece: &str) {
    let glued = text.chars().next_back().is_some_and(is_cjk) && piece.chars().next().is_some_and(is_cjk);
    if !text.is_empty() && !glued {
        text.push(' ');
    }
    text.push_str(piece);
}

fn join_words(words: &[Word]) -> String {
    let mut text = String::new();
    for word in words {
        append(&mut text, &word.text);
    }
    text
}

fn join_lines(lines: &[&TextLine], skip_words: usize) -> String {
    let mut text = String::new();
    for (i, line) in lines.iter().enumerate() {
        let piece = join_words(&line.words[if i == 0 { skip_words } else { 0 }..]);
        // "recog-" + "nized": only between lowercase letters, where a hyphen
        // is far more likely to come from wrapping than from the author.
        let hyphenated = text.strip_suffix('-').is_some_and(|t| t.ends_with(char::is_lowercase))
            && piece.starts_with(char::is_lowercase);
        if hyphenated {
            text.pop();
            text.push_str(&piece);
        } else {
            append(&mut text, &piece);
        }
    }
    text
}

/// Escapes what FastMD would otherwise read as inline Markdown or math.
fn escape(text: &str) -> String {
    let math = text.matches('$').count() > 1;
    let chars: Vec<char> = text.chars().collect();
    let mut out = String::with_capacity(text.len());
    for (i, &c) in chars.iter().enumerate() {
        let inside_word = i > 0
            && chars[i - 1].is_alphanumeric()
            && chars.get(i + 1).is_some_and(|n| n.is_alphanumeric());
        let special = match c {
            '\\' | '`' | '*' | '<' | '~' | '^' => true,
            '_' => !inside_word,
            '$' => math,
            '=' => chars.get(i + 1) == Some(&'=') && (i == 0 || chars[i - 1] != '='),
            _ => false,
        };
        if special {
            out.push('\\');
        }
        out.push(c);
    }
    out
}

/// Escapes a leading character that would turn the paragraph into a block.
fn escape_start(text: String) -> String {
    let first = text.split_whitespace().next().unwrap_or_default();
    let rule = text.len() >= 3 && text.chars().all(|c| matches!(c, '-' | '=' | ' '));
    let block = rule
        || text.starts_with(['>', '|'])
        || matches!(first, "-" | "+")
        || (!first.is_empty() && first.chars().all(|c| c == '#'));
    if block {
        return format!("\\{text}");
    }
    // A number that was not accepted as a list item.
    if let Some(digits) = first.strip_suffix(['.', ')'])
        && !digits.is_empty()
        && digits.bytes().all(|b| b.is_ascii_digit())
    {
        return format!("{digits}\\{}", &text[digits.len()..]);
    }
    text
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A line at (x, y) in a fixed-width font of the given height; `|` in the
    /// text jumps to the next 200-unit tab stop.
    fn line(x: f64, y: f64, h: f64, text: &str) -> Line {
        let advance = h * 0.6;
        let mut words = Vec::new();
        for (column, cell) in text.split('|').enumerate() {
            let mut at = x + 200.0 * column as f64;
            for word in cell.split_whitespace() {
                let width = advance * word.chars().count() as f64;
                words.push(Word {
                    text: word.into(),
                    rect: Rect { x0: at, y0: y, x1: at + width, y1: y + h },
                });
                at += width + advance;
            }
        }
        Line { words }
    }

    fn convert(lines: Vec<Line>) -> String {
        to_markdown(&[Page { height: 1000.0, lines }], false).remove(0)
    }

    #[test]
    fn wrapped_lines_join_and_gaps_split() {
        let md = convert(vec![
            line(100.0, 100.0, 10.0, "The quick brown fox jumps over the recog-"),
            line(100.0, 118.0, 10.0, "nized lazy dog and then keeps on running"),
            line(100.0, 136.0, 10.0, "home again."),
            line(100.0, 180.0, 10.0, "A second paragraph that is on its own."),
        ]);
        assert_eq!(
            md,
            "The quick brown fox jumps over the recognized lazy dog and then keeps on running \
             home again.\n\nA second paragraph that is on its own."
        );
    }

    #[test]
    fn short_line_ends_a_paragraph_without_a_gap() {
        let md = convert(vec![
            line(100.0, 100.0, 10.0, "First paragraph ends."),
            line(100.0, 118.0, 10.0, "Second paragraph runs on much longer here"),
            line(100.0, 136.0, 10.0, "and wraps."),
        ]);
        assert_eq!(md, "First paragraph ends.\n\nSecond paragraph runs on much longer here and wraps.");
    }

    #[test]
    fn columns_read_left_then_right() {
        let mut lines =
            vec![line(100.0, 60.0, 10.0, "A heading that stretches across both of the columns on this page here")];
        let columns = [
            ("one two three four", "nine ten eleven yes"),
            ("five six seven eight", "twelve more words ok"),
            ("ending the left side", "ending the right too"),
        ];
        for (i, (left, right)) in columns.iter().enumerate() {
            let y = 100.0 + 18.0 * i as f64;
            lines.push(line(400.0, y + 3.0, 10.0, right));
            lines.push(line(100.0, y, 10.0, left));
        }
        let md = convert(lines);
        let at = |s: &str| md.find(s).unwrap_or_else(|| panic!("{s} missing in {md}"));
        assert!(at("heading") < at("one two") && at("left side") < at("nine ten"), "{md}");
    }

    #[test]
    fn aligned_short_cells_make_a_table() {
        let md = convert(vec![
            line(100.0, 100.0, 10.0, "Name|Qty|Price"),
            line(100.0, 120.0, 10.0, "Apple|3|1.50"),
            line(100.0, 140.0, 10.0, "Pear|12|2.25"),
        ]);
        assert_eq!(
            md,
            "| Name | Qty | Price |\n| --- | --- | --- |\n| Apple | 3 | 1.50 |\n| Pear | 12 | 2.25 |"
        );
    }

    #[test]
    fn lists_keep_numbers_nesting_and_wrapped_text() {
        let md = convert(vec![
            line(100.0, 100.0, 10.0, "1. First item that wraps onto the"),
            line(120.0, 118.0, 10.0, "next line"),
            line(130.0, 136.0, 10.0, "• nested"),
            line(100.0, 154.0, 10.0, "2. Second"),
        ]);
        assert_eq!(md, "1. First item that wraps onto the next line\n   - nested\n2. Second");
    }

    #[test]
    fn a_number_out_of_sequence_is_not_a_list() {
        let md = convert(vec![line(100.0, 100.0, 10.0, "12. was the answer")]);
        assert_eq!(md, "12\\. was the answer");
    }

    #[test]
    fn only_large_titles_become_headings() {
        let mut lines =
            vec![line(100.0, 60.0, 20.0, "Big Title"), line(100.0, 120.0, 20.0, "A large sentence.")];
        for i in 0..4 {
            let y = 180.0 + 18.0 * f64::from(i);
            lines.push(line(100.0, y, 10.0, "Body text that is all the same length"));
        }
        let md = convert(lines);
        assert!(md.starts_with("# Big Title\n\nA large sentence.\n\nBody text"), "{md}");
    }

    #[test]
    fn page_numbers_in_the_margin_are_dropped() {
        let md = convert(vec![line(100.0, 500.0, 10.0, "42"), line(100.0, 975.0, 10.0, "- 7 -")]);
        assert_eq!(md, "42");
    }

    #[test]
    fn markdown_characters_are_escaped() {
        assert_eq!(escape("a*b <c> snake_case _x $1 $2"), "a\\*b \\<c> snake_case \\_x \\$1 \\$2");
        assert_eq!(escape_start("# not a heading".into()), "\\# not a heading");
    }

    #[test]
    fn cjk_words_join_without_spaces() {
        assert_eq!(convert(vec![line(100.0, 100.0, 10.0, "日 本 語 OCR")]), "日本語 OCR");
    }

    #[test]
    fn right_to_left_lines_keep_the_engine_order() {
        let mut lines = vec![line(100.0, 100.0, 10.0, "c b a")];
        lines[0].words.reverse();
        assert_eq!(to_markdown(&[Page { height: 1000.0, lines }], true), ["a b c"]);
    }
}
