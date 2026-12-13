-- FastMD ODT export filter, passed to the bundled document converter with
-- --lua-filter when the document has ==mark== text (see
-- ExportManager::exportViaConverter). The ODT writer drops the highlight Span
-- and keeps only its text; write it with the reference document's
-- "Highlighted" character style instead.

function Span(el)
  if el.classes:includes('mark') and not el.attributes['custom-style'] then
    el.attributes['custom-style'] = 'Highlighted'
    return el
  end
end
