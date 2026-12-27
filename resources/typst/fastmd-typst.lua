-- fastmd-typst.lua
-- Weavon (Pandoc-compatible) Lua filter for FastMD's Professional PDF export.
-- Ported from the md2pdf filter by the FastMD author, then extended. It fixes
-- the parts of a Markdown document that the Typst writer drops or renders
-- badly:
--   <div style="break-after: page;"></div>   -> page break (#pagebreak)
--   <br>                                      -> line break (#linebreak)
--   <img src="..." alt="..." width="...">     -> image
--       alt text is kept as image metadata.
--   Math and chemistry -> native Typst (fastmd-math.lua, fastmd-chemistry.lua,
--       loaded with the first formula).
--   ```mermaid -> #image("fastmd-mermaid:<source>"), which TypstExport
--       replaces by the rendered diagram.
--   Tables: fixed column ratios are removed so Typst sizes columns by
--       content (`auto` columns).
--   > [!NOTE] ...                             -> quote with a bold title and
--       the label <fastmd-callout-note>
--   <kbd>, <u>, <sub>, <sup>, <b>, <a>...     -> the matching Typst markup
--   A footnote cited again                    -> #footnote(<label>)
-- Block-level HTML (<table>, <ul>, <details>...) is turned into ordinary
-- elements first, by fastmd-html.lua.
--
-- The output must compile with any template, including customized copies of
-- older ones: write only native Typst, and pass extra meaning as labels the
-- template may style (<fastmd-callout-*>, <fastmd-kbd>), never as calls to
-- functions the template would have to define.
--
-- Speed and size: the document reaches Lua one element at a time, and only
-- what a function touches is copied. Never walk the whole document
-- (a Pandoc function, doc:walk, a Blocks function): that copies it at once and fails
-- on very large files ("the Lua AST reached the node limit"). Looking at
-- every inline (Inlines, `for _, x in ipairs(el.content)`) costs more than
-- the rest of the conversion, so it is done only in blocks that the first
-- pass saw HTML in. A list hands over all its items, so lists have no function
-- either; ExportManager writes finished tasks as "☑" beforehand.

local function trim(s)
  return (s:gsub("^%s+", ""):gsub("%s+$", ""))
end

local ENTITY = { amp = "&", lt = "<", gt = ">", quot = '"', apos = "'", nbsp = "\u{a0}" }

local function attr_of(tag, name)
  local rest = tag:match("^<[%w:-]+(.*)$") or ""
  local at = 1
  while true do
    local key, after = rest:match("^%s*([%w_:-]+)()", at)
    if not key then return nil end
    local value, next_at
    local start = rest:match("^%s*=%s*()", after)
    if start then
      value, next_at = rest:match('^"([^"]*)"()', start)
      if not next_at then value, next_at = rest:match("^'([^']*)'()", start) end
      if not next_at then value, next_at = rest:match("^([^%s\"'<>`]+)()", start) end
      if not next_at then return nil end
    end
    if key:lower() == name and value then
      return (value:gsub("&([#%w]+);", function(entity)
        local point = tonumber(entity:match("^#(%d+)$") or "")
          or tonumber(entity:match("^#[xX]([%da-fA-F]+)$") or "", 16)
        if point and point > 0 and point <= 0x10ffff and not (point >= 0xd800 and point <= 0xdfff) then
          return utf8.char(point)
        end
        return ENTITY[entity]
      end))
    end
    at = next_at or after
  end
end

local function is_br(text)
  return text:match("^<[Bb][Rr]%s*/?>$") ~= nil
end

local function is_img(text)
  return text:match("^<[Ii][Mm][Gg][%s/>]") ~= nil
end

-- Typst string literal: double quotes, with \ and " escaped.
local function typst_str(s)
  s = s:gsub("\\", "\\\\"):gsub('"', '\\"'):gsub("[\r\n]+", " ")
  return '"' .. s .. '"'
end

local function image_dimension(tag, style, name)
  local value = style:match("[;%s]" .. name .. "%s*:%s*([^;]+)") or attr_of(tag, name) or ""
  local amount, unit = value:match("^%s*(%d+%.?%d*)%s*(%%?%a*)%s*$")
  amount = tonumber(amount)
  if not amount or amount <= 0 or amount > 100000 then return nil end
  if unit == "px" or unit == "" then
    return string.format("%.3fin", amount / 96)
  end
  if (unit == "%" and name == "width") or unit == "in" or unit == "pt" or unit == "cm" or unit == "mm" then
    return string.format("%.3f%s", amount, unit)
  end
end

-- Markdown {width=...}: the rules of MarkdownExtensions.cpp, so that the
-- preview and this export accept the same values. An invalid value keeps the
-- block as text; a percentage height is dropped.
local SIZE_UNITS = { [""] = "", px = "px", cm = "cm", mm = "mm", ["in"] = "in", inch = "in", pt = "pt", ["%"] = "%" }

local function attribute_length(value)
  local amount, unit = trim(value):match("^(%d+%.?%d*)([%a%%]*)$")
  local number = tonumber(amount)
  unit = SIZE_UNITS[unit]
  if not number or not unit or number <= 0 or number > 100000 then return nil end
  return amount .. unit
end

-- Applies the rules to an Image; returns the literal block when it is invalid.
local function size_attributes(el)
  local width, height = el.attributes.width, el.attributes.height
  if not width and not height then return nil end
  local w = width and attribute_length(width)
  local h = height and attribute_length(height)
  if (width and not w) or (height and not h) then
    local parts = {}
    if el.identifier ~= "" then parts[#parts + 1] = "#" .. el.identifier end
    for _, class in ipairs(el.classes) do parts[#parts + 1] = "." .. class end
    for key, value in pairs(el.attributes) do
      if value == "" or value:match("[%s\"'{}=]") then value = '"' .. value .. '"' end
      parts[#parts + 1] = key .. "=" .. value
    end
    el.attributes.width, el.attributes.height = nil, nil
    return "{" .. table.concat(parts, " ") .. "}"
  end
  el.attributes.width = w
  el.attributes.height = h and not h:find("%", 1, true) and h or nil
  return nil
end

local function remote_image(src)
  local lower = src:lower()
  return lower:match("^https?://") or lower:match("^//")
end

-- Typst code for the image of an <img> tag, or nil without a src.
local function image_call(tag)
  local src = attr_of(tag, "src")
  if not src or src == "" then
    return nil
  end
  local alt = attr_of(tag, "alt") or ""
  local args = { typst_str(remote_image(src) and "fastmd-remote:" .. src or src) }
  local style = ";" .. (attr_of(tag, "style") or ""):lower()
  local w = image_dimension(tag, style, "width")
  local h = image_dimension(tag, style, "height")
  if w then table.insert(args, "width: " .. w) end
  if h then table.insert(args, "height: " .. h) end
  if w and h then table.insert(args, 'fit: "contain"') end
  if alt ~= "" then
    table.insert(args, "alt: " .. typst_str(alt))
  end
  return "image(" .. table.concat(args, ", ") .. ")"
end

-- ---------------------------------------------------------------------------
-- Pass 1: what the document contains
-- ---------------------------------------------------------------------------

-- Internal links (tables of contents) use GitHub-style anchors such as
-- #1-5-dev-vs-..., while the reader creates other identifiers (dev-vs-...).
-- Match on the heading's letters and digits (ignoring dashes, dots,
-- brackets...) so the link reaches the right Typst label.
local ids = {}            -- labels the writer creates (headings, divs, spans)
local heading_by_key = {}
-- <a id="..."> / <a name="...">: name -> false until its label is written.
local anchors = {}

local function anchor_of(text)
  if not text:match("^<[Aa]%s") then
    return nil
  end
  local id = attr_of(text, "id") or attr_of(text, "name")
  if id and id ~= "" then
    return id
  end
  return nil
end

local function key_of(s)
  s = pandoc.text.lower(s):gsub("[%z\1-\47\58-\96\123-\127]", "")
  if s:find("[\xC2\xE2\xE3\xEF\xF0]") then -- punctuation, symbols and emoji beyond ASCII
    s = s:gsub("\xC2[\x80-\xBF]", ""):gsub("\xE2[\x80-\xAF][\x80-\xBF]", ""):gsub("\xE3\x80[\x80-\x9F]", "")
      :gsub("\xEF\xBC[\x80-\x8F]", ""):gsub("\xEF\xB8[\x80-\x8F]", ""):gsub("\xF0\x9F[\x80-\xBF][\x80-\xBF]", "")
  end
  return s
end

-- Blocks holding text are counted in document order, the same way in passes 1
-- and 2; html_blocks has the numbers of those with inline HTML. The blocks of
-- a footnote are counted inside the block citing it, so HTML after a citation
-- also marks the blocks around it.
local count = 0
local around = {}
local html_blocks = {}

local function next_block()
  count = count + 1
end

local survey = {
  traverse = "topdown",
  Para = next_block,
  Plain = next_block,
  LineBlock = next_block,
  DefinitionList = next_block,
  Header = function(h)
    next_block()
    ids[h.identifier] = true
    local key = key_of(pandoc.utils.stringify(h.content))
    heading_by_key[key] = heading_by_key[key] or {}
    table.insert(heading_by_key[key], h.identifier)
  end,
  Note = function()
    around[count + 1] = count
  end,
  Div = function(el)
    if el.identifier ~= "" then ids[el.identifier] = true end
  end,
  Span = function(el)
    if el.identifier ~= "" then ids[el.identifier] = true end
  end,
  RawInline = function(el)
    if el.format ~= "html" then return nil end
    local block = count
    while block and not html_blocks[block] do
      html_blocks[block] = true
      block = around[block]
    end
    local id = anchor_of(trim(el.text))
    if id then
      anchors[id] = false
    end
  end,
}

-- ---------------------------------------------------------------------------
-- Pass 2: inline HTML
-- ---------------------------------------------------------------------------

local math
local function math_module()
  if not math then
    math = dofile(pandoc.path.join({ pandoc.path.directory(PANDOC_SCRIPT_FILE), "fastmd-math.lua" }))
  end
  return math
end

local function anchor_label(id)
  anchors[id] = true
  return pandoc.RawInline("typst", "#metadata(none)#label(" .. typst_str(id) .. ")")
end

-- Wraps inlines in a Typst call that takes content.
local function wrapped(call, content)
  local out = pandoc.Inlines({ pandoc.RawInline("typst", "#" .. call .. "[") })
  out:extend(content)
  out:insert(pandoc.RawInline("typst", "]"))
  return out
end

-- style="color: ...; background-color: ...", or <font color="...">.
local function colored(content, style, name)
  local color = name or (";" .. style):match("[;%s]color%s*:%s*([^;]+)")
  local back = style:match("background%-color%s*:%s*([^;]+)") or style:match("background%s*:%s*([^;]+)")
  color = color and math_module().color(color)
  back = back and math_module().color(back)
  if color then content = wrapped("text(fill: " .. color .. ")", content) end
  if back then content = wrapped("highlight(fill: " .. back .. ")", content) end
  return (color or back) and content or nil
end

-- Inline HTML arrives as separate opening and closing tags; pair them and use
-- the native element. Tags without a partner are left alone (and dropped).
local INLINE_TAGS = {
  u = pandoc.Underline, ins = pandoc.Underline,
  sub = pandoc.Subscript, sup = pandoc.Superscript,
  s = pandoc.Strikeout, del = pandoc.Strikeout, strike = pandoc.Strikeout,
  b = pandoc.Strong, strong = pandoc.Strong,
  i = pandoc.Emph, em = pandoc.Emph, cite = pandoc.Emph, var = pandoc.Emph, dfn = pandoc.Emph,
  mark = function(content) return pandoc.Span(content, { class = "mark" }) end,
  small = function(content) return wrapped("text(size: 0.85em)", content) end,
  big = function(content) return wrapped("text(size: 1.2em)", content) end,
  q = function(content) return pandoc.Quoted("DoubleQuote", content) end,
}
local OTHER_TAGS = { code = true, samp = true, tt = true, kbd = true, a = true, font = true }

local function html_element(name, tag, content)
  if INLINE_TAGS[name] then
    return INLINE_TAGS[name](content)
  elseif name == "code" or name == "samp" or name == "tt" then
    return pandoc.Code(pandoc.utils.stringify(content))
  elseif name == "kbd" then
    local key = pandoc.utils.stringify(content)
    return pandoc.RawInline("typst", "#raw(" .. typst_str(key) .. ")<fastmd-kbd>")
  elseif name == "a" then
    local href = attr_of(tag, "href")
    if href and href ~= "" then
      return pandoc.Link(content, href)
    end
  elseif name == "font" then
    return colored(content, "", attr_of(tag, "color") or "")
  end
  return nil
end

local function open_tag(inl)
  if inl.t ~= "RawInline" or inl.format ~= "html" or inl.text:match("/>%s*$") then
    return nil
  end
  local name = inl.text:match("^<(%a+)[%s>]")
  return name and name:lower()
end

local function close_tag(inl)
  if inl.t ~= "RawInline" or inl.format ~= "html" then
    return nil
  end
  local name = inl.text:match("^</(%a+)%s*>")
  return name and name:lower()
end

-- One pass over the list with a stack of open tags, so a paragraph with many
-- tags stays linear.
local function pair_tags(list)
  local stack = {}
  local out, changed = pandoc.Inlines({}), false
  for _, inl in ipairs(list) do
    local name = open_tag(inl)
    local closed = not name and close_tag(inl)
    local from
    if closed then
      for i = #stack, 1, -1 do
        if stack[i].name == closed then
          from = i
          break
        end
      end
    end
    if name and (INLINE_TAGS[name] or OTHER_TAGS[name]) then
      table.insert(stack, { name = name, tag = inl, before = out })
      out = pandoc.Inlines({})
    elseif from then
      -- Tags opened inside and never closed: keep what they hold.
      while #stack > from do
        local open = table.remove(stack)
        open.before:insert(open.tag)
        open.before:extend(out)
        out = open.before
      end
      local open = table.remove(stack)
      local content = out
      out = open.before
      local id = closed == "a" and anchor_of(trim(open.tag.text))
      if id and anchors[id] == false and not ids[id] then
        out:insert(anchor_label(id))
      end
      local element = #content > 0 and html_element(closed, open.tag.text, content)
      if element and pandoc.utils.type(element) == "Inlines" then
        out:extend(element)
      elseif element then
        out:insert(element)
      else
        out:extend(content)
      end
      changed = true
    else
      out:insert(inl)
    end
  end
  while #stack > 0 do
    local open = table.remove(stack)
    open.before:insert(open.tag)
    open.before:extend(out)
    out = open.before
  end
  return changed and out or nil
end

local position = 0 -- counts like `count` in pass 1

local function html_text(el)
  position = position + 1
  if not html_blocks[position] then
    return nil
  end
  if el.t == "Para" or el.t == "Plain" then
  end
  if el.content and el.t ~= "DefinitionList" and el.t ~= "LineBlock" then
    el.content = el.content:walk({ Inlines = pair_tags })
    return el
  end
  return el:walk({ Inlines = pair_tags })
end

local inline_html = {
  traverse = "topdown",
  Para = html_text,
  Plain = html_text,
  LineBlock = html_text,
  DefinitionList = html_text,
  Header = html_text,
}

-- ---------------------------------------------------------------------------
-- Pass 3: everything else
-- ---------------------------------------------------------------------------

-- Top-down traversal: a block is handled before what it holds.
local main = { traverse = "topdown" }

function main.Link(el)
  if el.target:sub(1, 1) ~= "#" then
    return nil
  end
  local id = el.target:sub(2):gsub("%%(%x%x)", function(hex) return string.char(tonumber(hex, 16)) end)
  if ids[id] then
    if el.target ~= "#" .. id then
      el.target = "#" .. id
      return el
    end
    return nil
  end
  if anchors[id] ~= nil then
    return pandoc.Inlines({
      pandoc.RawInline("typst", "#link(label(" .. typst_str(id) .. "))["),
      pandoc.Span(el.content),
      pandoc.RawInline("typst", "]"),
    })
  end
  local key = key_of(id)
  local match = key ~= "" and heading_by_key[key]
  local nth = 1
  if not match then -- GitHub numbers repeated headings: #setup, #setup-1, ...
    local base, number = id:match("^(.+)%-(%d+)$")
    match = base and heading_by_key[key_of(base)]
    nth = number and tonumber(number) + 1 or 1
  end
  if match then
    el.target = "#" .. (match[nth] or match[1])
    return el
  end
  -- No heading matches: keep the text without the link so Typst does not fail.
  io.stderr:write("fastmd: kept the text of an internal link with no matching heading: " .. el.target .. "\n")
  return el.content
end

-- <span style="color: ...">
function main.Span(el)
  local style = el.attributes.style
  if style and el.identifier == "" then
    return colored(el.content, style)
  end
  return nil
end

-- <div style="break-after: page;"></div> is read as a Div (not a RawBlock).
-- break-before puts the break before the content, break-after after it.
-- <div align="center"> aligns its content.
function main.Div(el)
  local style = (el.attributes.style or ""):lower()
  local has_class = false
  for _, c in ipairs(el.classes) do
    if c == "page-break" then has_class = true end
  end
  local before = style:find("break%-before%s*:%s*page") ~= nil
    or style:find("page%-break%-before%s*:%s*always") ~= nil
  local after = has_class
    or style:find("break%-after%s*:%s*page") ~= nil
    or style:find("page%-break%-after%s*:%s*always") ~= nil
  local align = (el.attributes.align or style:match("text%-align%s*:%s*(%a+)") or ""):lower()
  if align ~= "center" and align ~= "right" and align ~= "left" and align ~= "justify" then align = nil end
  if (not before and not after and not align) or el.identifier ~= "" then
    return nil
  end
  local blocks = {}
  if before then
    table.insert(blocks, pandoc.RawBlock("typst", "#pagebreak()"))
  end
  if align then
    local justify = align == "justify"
    table.insert(blocks, pandoc.RawBlock("typst", "#align(" .. (justify and "left" or align)
      .. ")[#set par(justify: " .. tostring(justify) .. ")"))
  end
  for _, b in ipairs(el.content) do
    table.insert(blocks, b)
  end
  if align then
    table.insert(blocks, pandoc.RawBlock("typst", "]"))
  end
  if after then
    table.insert(blocks, pandoc.RawBlock("typst", "#pagebreak()"))
  end
  return blocks
end

-- A Mermaid fence: TypstExport renders the source and puts the diagram's file
-- in place of this name (or shows the source when it cannot be rendered).
function main.CodeBlock(el)
  if el.classes[1] ~= "mermaid" then
    return nil
  end
  local source = el.text:gsub("\\", "\\\\"):gsub('"', '\\"'):gsub("\r", ""):gsub("\n", "\\n")
  return pandoc.RawBlock("typst", '#image("fastmd-mermaid:' .. source .. '")')
end

-- Alerts: "> [!NOTE]" opens a quote. The label carries the type; a template
-- that does not know it still shows a quote with a bold title.
local CALLOUTS = { NOTE = true, TIP = true, IMPORTANT = true, WARNING = true, CAUTION = true }

function main.BlockQuote(el)
  local first = el.content[1]
  if not first or (first.t ~= "Para" and first.t ~= "Plain") or first.content[1].t ~= "Str" then
    return nil
  end
  local kind = first.content[1].text:match("^%[!(%a+)%]$")
  kind = kind and kind:upper()
  if not CALLOUTS[kind] then
    return nil
  end
  local rest = pandoc.Inlines({})
  for i = 2, #first.content do
    local t = first.content[i].t
    if #rest > 0 or (t ~= "SoftBreak" and t ~= "LineBreak" and t ~= "Space") then
      rest:insert(first.content[i])
    end
  end
  local blocks = pandoc.Blocks({
    pandoc.RawBlock("typst", "#quote(block: true)["),
    pandoc.RawBlock("typst", "#strong[" .. kind .. "] <fastmd-callout-title>#parbreak()"),
  })
  if #rest > 0 then
    blocks:insert(pandoc.Para(rest))
  end
  for i = 2, #el.content do
    blocks:insert(el.content[i])
  end
  blocks:insert(pandoc.RawBlock("typst", "] <fastmd-callout-" .. kind:lower() .. ">"))
  return blocks
end

-- Terms sharing a definition arrive as one term with line breaks. A Typst term
-- hangs its second line, so each becomes a term of its own, the last one with
-- the definitions.
function main.DefinitionList(el)
  local out, changed = {}, false
  for _, item in ipairs(el.content) do
    local term, definitions = pandoc.Inlines({}), item[2]
    for _, inl in ipairs(item[1]) do
      if inl.t == "LineBreak" or (inl.t == "RawInline" and inl.text == "#linebreak()") then
        table.insert(out, { term, { pandoc.Blocks({ pandoc.Plain({ pandoc.RawInline("typst", "#none") }) }) } })
        term, changed = pandoc.Inlines({}), true
      else
        term:insert(inl)
      end
    end
    for _, blocks in ipairs(definitions) do
      -- The writer runs neighbouring Plain blocks together.
      for i = 2, #blocks do
        if blocks[i].t == "Plain" and blocks[i - 1].t == "Plain" then
          blocks[i - 1] = pandoc.Para(blocks[i - 1].content)
          changed = true
        end
      end
    end
    table.insert(out, { term, definitions })
  end
  return changed and pandoc.DefinitionList(out) or nil
end

-- FastMD tags footnote definitions with `n`{=fastmd-note}. The writer repeats
-- the whole note at every citation; later ones refer to the first instead.
local seen_notes = {}

function main.Note(el)
  local first = el.content[1]
  local tag = first and (first.t == "Para" or first.t == "Plain") and first.content[1]
  if not tag or tag.t ~= "RawInline" or tag.format ~= "fastmd-note" then
    return nil
  end
  local label = "<fastmd-note-" .. tag.text .. ">"
  if seen_notes[tag.text] then
    return pandoc.RawInline("typst", "#footnote(" .. label .. ")")
  end
  seen_notes[tag.text] = true
  first.content:remove(1)
  el.content[1] = first
  return pandoc.Inlines({ el, pandoc.RawInline("typst", label) })
end

local MEDIA = { video = true, audio = true, iframe = true, embed = true }

function main.RawInline(el)
  if el.format ~= "html" then
    return nil
  end
  local text = trim(el.text)
  if is_br(text) then
    return pandoc.RawInline("typst", "#linebreak()")
  end
  if is_img(text) then
    -- An image inside a sentence: inline, without a caption.
    local img = image_call(text)
    if img then
      return pandoc.RawInline("typst", "#" .. img)
    end
  end
  -- <a name="..."> without a closing tag.
  local id = anchor_of(text)
  if id and anchors[id] == false and not ids[id] then
    return anchor_label(id)
  end
  -- Nothing to print for a player: keep its address.
  local name = text:match("^<(%a+)")
  if name and MEDIA[name:lower()] then
    local src = attr_of(text, "src")
    if src and src ~= "" then
      return pandoc.Link({ pandoc.Str(src) }, src)
    end
  end
  return nil
end

function main.Image(el)
  local literal = size_attributes(el)
  local src = el.src
  -- A data: URL is decoded into the document by the writer itself.
  if not src:lower():match("^data:") then
    if remote_image(src) then src = "fastmd-remote:" .. src end
    -- The writer decodes %xx once, which would change a web address such as a
    -- signed URL: TypstExport needs it as written.
    el.src = src:gsub("%%", "%%25")
  end
  if literal then return { el, pandoc.Str(literal) } end
  return el
end

function main.RawBlock(el)
  if el.format ~= "html" then
    return nil
  end
  local text = trim(el.text)
  if is_br(text) then
    return pandoc.RawBlock("typst", "#linebreak()")
  end
  local inline = main.RawInline(pandoc.RawInline("html", text))
  return inline and pandoc.Plain({ inline }) or nil
end

-- Tables: the reader sizes columns from the length of the |---| rule in the
-- Markdown, so a column holding only a number can still be wide. Make every
-- column `auto`; the template sizes them to the page. A column without `:` is
-- left-aligned, as in the preview (the writer's `auto` would inherit the
-- figure's centering), and noted in the first header cell, so a template may
-- align it differently without overriding the ones the author chose.
function main.Table(tbl)
  local unaligned = {}
  for i, spec in ipairs(tbl.colspecs) do
    local align = spec[1]
    if align == "AlignDefault" then
      align = "AlignLeft"
      if i > 1 then unaligned[#unaligned + 1] = tostring(i - 1) end
    end
    tbl.colspecs[i] = { align }
  end
  local head = tbl.head
  local row = head.rows[1]
  local cell = row and row.cells[1]
  local last = cell and cell.contents[#cell.contents]
  if #unaligned > 0 and last and (last.t == "Plain" or last.t == "Para") then
    local inlines = last.content
    inlines:insert(pandoc.RawInline("typst",
      "#metadata((" .. table.concat(unaligned, ", ") .. ",))<fastmd-unaligned>"))
    last.content = inlines
    local contents = cell.contents
    contents[#contents] = last
    cell.contents = contents
    local cells = row.cells
    cells[1] = cell
    row.cells = cells
    local rows = head.rows
    rows[1] = row
    head.rows = rows
    tbl.head = head
  end
  return tbl
end

-- Every formula goes through fastmd-math.lua. One it cannot convert is shown
-- as its source, like KaTeX does.
function main.Math(el)
  local code = math_module().formula(el.text, el.mathtype == "DisplayMath")
  if code then
    return pandoc.RawInline("typst", code)
  end
  io.stderr:write("fastmd: formula shown as source: " .. el.text:sub(1, 60):gsub("%s+", " ") .. "\n")
  return pandoc.Code(el.text)
end

return { survey, inline_html, main }
