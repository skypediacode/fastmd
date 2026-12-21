-- fastmd-typst.lua
-- Weavon (Pandoc-compatible) Lua filter for FastMD's Professional PDF export.
-- Ported from the md2pdf filter by the FastMD author, then extended with
-- alerts, inline HTML, HTML anchors, task marks and repeated footnotes.
-- It fixes the parts of a Markdown document that the Typst writer drops or
-- renders badly:
--   <div style="break-after: page;"></div>   -> page break (#pagebreak)
--   <br>                                      -> line break (#linebreak)
--   <img src="..." alt="..." width="...">     -> image
--       alone in a paragraph/block it becomes a #figure captioned with alt,
--       inside a sentence an inline #image.
--   Math with multi-line environments (cases, array, matrix, aligned...) ->
--       native Typst (cases(...), mat(...), rows aligned on &); the TeX to
--       Typst converter turns cases and one-column matrices into "{a \\ b"
--       and drops matrix delimiters.
--   Tables: fixed column ratios are removed so Typst sizes columns by
--       content (`auto` columns).
--   > [!NOTE] ...                             -> quote with a bold title and
--       the label <fastmd-callout-note>
--   <kbd>, <u>, <sub>, <sup>, <b>, <a>...     -> the matching Typst markup
--   - [x] task                                -> "☑" as in the preview
--   A footnote cited again                    -> #footnote(<label>)
-- Other HTML (<p>, <style>, plain <div>...) keeps the default behavior.
--
-- The output must compile with any template, including customized copies of
-- older ones: write only native Typst, and pass extra meaning as labels the
-- template may style (<fastmd-callout-*>, <fastmd-kbd>), never as calls to
-- functions the template would have to define.

-- Top-down traversal: Para/Plain are handled before their RawInline children
-- change, so a paragraph holding only an image is recognized.
traverse = "topdown"

local function trim(s)
  return (s:gsub("^%s+", ""):gsub("%s+$", ""))
end

local function attr_of(tag, name)
  return tag:match(name .. '%s*=%s*"([^"]*)"')
    or tag:match(name .. "%s*=%s*'([^']*)'")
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

-- HTML width (px, or a bare number) to Typst inches (96 px = 1 inch).
local function width_in(tag)
  local width = attr_of(tag, "width")
  if not width then
    return nil
  end
  local px = width:match("^%s*(%d+%.?%d*)%s*px%s*$")
    or width:match("^%s*(%d+%.?%d*)%s*$")
  if not px then
    return nil
  end
  return string.format("%.3fin", tonumber(px) / 96)
end

-- Typst code for the image of an <img> tag, or nil without a src.
local function image_call(tag)
  local src = attr_of(tag, "src")
  if not src or src == "" then
    return nil
  end
  local alt = attr_of(tag, "alt") or ""
  local args = { typst_str(src) }
  local w = width_in(tag)
  if w then
    table.insert(args, "width: " .. w)
  end
  if alt ~= "" then
    table.insert(args, "alt: " .. typst_str(alt))
  end
  return "image(" .. table.concat(args, ", ") .. ")"
end

local function figure_call(tag)
  local img = image_call(tag)
  if not img then
    return nil
  end
  local alt = attr_of(tag, "alt") or ""
  if alt == "" then
    return "#figure(" .. img .. ")"
  end
  return "#figure(" .. img .. ", caption: [#" .. typst_str(alt) .. "])"
end

-- Internal links (tables of contents) use GitHub-style anchors such as
-- #1-5-dev-vs-..., while the reader creates other identifiers (dev-vs-...).
-- Match on the heading's letters and digits (ignoring dashes, dots,
-- brackets...) so the link reaches the right Typst label.
local heading_ids = {}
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

-- Keep only a-z and 0-9 (not %w, which depends on the Windows code page).
local function key_of(s)
  return (s:lower():gsub("[^a-z0-9]", ""))
end

function Pandoc(doc)
  doc:walk({
    Header = function(h)
      heading_ids[h.identifier] = true
      local key = key_of(pandoc.utils.stringify(h.content))
      if heading_by_key[key] == nil then
        heading_by_key[key] = h.identifier
      end
    end,
    RawInline = function(el)
      local id = el.format == "html" and anchor_of(trim(el.text))
      if id then
        anchors[id] = false
      end
    end,
  })
  return nil
end

function Link(el)
  if el.target:sub(1, 1) ~= "#" then
    return nil
  end
  local id = el.target:sub(2)
  if heading_ids[id] then
    return nil
  end
  if anchors[id] ~= nil then
    return pandoc.Inlines({
      pandoc.RawInline("typst", "#link(label(" .. typst_str(id) .. "))["),
      pandoc.Span(el.content),
      pandoc.RawInline("typst", "]"),
    })
  end
  local match = heading_by_key[key_of(id)]
  if match then
    el.target = "#" .. match
    return el
  end
  -- No heading matches: keep the text without the link so Typst does not fail.
  io.stderr:write("fastmd: kept the text of an internal link with no matching heading: " .. el.target .. "\n")
  return el.content
end

-- <div style="break-after: page;"></div> is read as a Div (not a RawBlock).
-- break-before puts the break before the content, break-after after it.
function Div(el)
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
  if not before and not after then
    return nil
  end
  local blocks = {}
  if before then
    table.insert(blocks, pandoc.RawBlock("typst", "#pagebreak()"))
  end
  for _, b in ipairs(el.content) do
    table.insert(blocks, b)
  end
  if after then
    table.insert(blocks, pandoc.RawBlock("typst", "#pagebreak()"))
  end
  return blocks
end

-- A paragraph (Para or Plain, e.g. inside <p align="center">) holding only an
-- <img> tag becomes a captioned figure.
local function single_image_block(el)
  local items = {}
  for _, inl in ipairs(el.content) do
    if inl.t ~= "Space" and inl.t ~= "SoftBreak" then
      table.insert(items, inl)
    end
  end
  if #items ~= 1 then
    return nil
  end
  local inl = items[1]
  if inl.t == "RawInline" and inl.format == "html" and is_img(trim(inl.text)) then
    local code = figure_call(trim(inl.text))
    if code then
      return pandoc.RawBlock("typst", code)
    end
  end
  return nil
end

function Para(el)
  return single_image_block(el)
end

function Plain(el)
  return single_image_block(el)
end

-- Inline HTML arrives as separate opening and closing tags; pair them and use
-- the native element. Tags without a partner are left alone (and dropped).
local INLINE_TAGS = {
  u = pandoc.Underline, ins = pandoc.Underline,
  sub = pandoc.Subscript, sup = pandoc.Superscript,
  s = pandoc.Strikeout, del = pandoc.Strikeout, strike = pandoc.Strikeout,
  b = pandoc.Strong, strong = pandoc.Strong,
  i = pandoc.Emph, em = pandoc.Emph,
}

local function html_element(name, tag, content)
  if INLINE_TAGS[name] then
    return INLINE_TAGS[name](content)
  elseif name == "code" then
    return pandoc.Code(pandoc.utils.stringify(content))
  elseif name == "kbd" then
    local key = pandoc.utils.stringify(content)
    return pandoc.RawInline("typst", "#raw(" .. typst_str(key) .. ")<fastmd-kbd>")
  elseif name == "a" then
    local href = attr_of(tag, "href")
    if href and href ~= "" then
      return pandoc.Link(content, href)
    end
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

local function closes(inl, name)
  return inl.t == "RawInline" and inl.format == "html"
    and (inl.text:match("^</(%a+)%s*>") or ""):lower() == name
end

local function pair_tags(list)
  local out, changed, i = pandoc.Inlines({}), false, 1
  while i <= #list do
    local inl, last, element = list[i], nil, nil
    local name = open_tag(inl)
    if name and (INLINE_TAGS[name] or name == "code" or name == "kbd" or name == "a") then
      local depth = 1
      for j = i + 1, #list do
        if open_tag(list[j]) == name then
          depth = depth + 1
        elseif closes(list[j], name) then
          depth = depth - 1
          if depth == 0 then
            last = j
            break
          end
        end
      end
    end
    if last then
      local inner = pandoc.Inlines({})
      for j = i + 1, last - 1 do
        inner:insert(list[j])
      end
      inner = pair_tags(inner) or inner
      local id = name == "a" and anchor_of(trim(inl.text))
      if id and anchors[id] == false and not heading_ids[id] then
        anchors[id] = true
        out:insert(pandoc.RawInline("typst", "#metadata(none)#label(" .. typst_str(id) .. ")"))
        changed = true
      end
      element = #inner > 0 and html_element(name, inl.text, inner)
      if element then
        out:insert(element)
      else
        out:extend(inner)
      end
      changed = true
      i = last + 1
    else
      out:insert(inl)
      i = i + 1
    end
  end
  return changed and out or nil
end

function Inlines(list)
  return pair_tags(list)
end

-- Alerts: "> [!NOTE]" opens a quote. The label carries the type; a template
-- that does not know it still shows a quote with a bold title.
local CALLOUTS = { NOTE = true, TIP = true, IMPORTANT = true, WARNING = true, CAUTION = true }

function BlockQuote(el)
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

-- The reader marks a finished task "☒"; the preview and Standard PDF show "☑".
local function check_marks(el)
  for _, item in ipairs(el.content) do
    local block = item[1]
    local first = block and (block.t == "Plain" or block.t == "Para") and block.content[1]
    if first and first.t == "Str" and first.text == "\xE2\x98\x92" then
      block.content[1] = pandoc.Str("\xE2\x98\x91")
    end
  end
  return el
end

BulletList = check_marks
OrderedList = check_marks

-- FastMD tags footnote definitions with `n`{=fastmd-note}. The writer repeats
-- the whole note at every citation; later ones refer to the first instead.
local seen_notes = {}

function Note(el)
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

function RawInline(el)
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
  return nil
end

function RawBlock(el)
  if el.format ~= "html" then
    return nil
  end
  local text = trim(el.text)
  if is_br(text) then
    return pandoc.RawBlock("typst", "#linebreak()")
  end
  if is_img(text) then
    local code = figure_call(text)
    if code then
      return pandoc.RawBlock("typst", code)
    end
  end
  return nil
end

-- ---------------------------------------------------------------------------
-- Tables: the reader sizes columns from the length of the |---| rule in the
-- Markdown, so a column holding only a number can still be wide. Make every
-- column `auto` so Typst measures the content: short columns fit tightly and
-- long ones take the rest and wrap. A column without `:` is left-aligned, as
-- in the preview; the writer's `auto` would inherit the figure's centering.
-- ---------------------------------------------------------------------------
function Table(tbl)
  for i, spec in ipairs(tbl.colspecs) do
    local align = spec[1]
    if align == "AlignDefault" then align = "AlignLeft" end
    tbl.colspecs[i] = { align }
  end
  return tbl
end

-- ---------------------------------------------------------------------------
-- Multi-line math
-- ---------------------------------------------------------------------------
-- Split the TeX formula on \begin{...}...\end{...} environments, convert each
-- environment to Typst (recursing into cells and nested environments) and
-- hand the rest to the TeX -> Typst converter. Anything that cannot be
-- handled returns nil and the formula stays as the converter writes it.

local CASES = { cases = true, dcases = true }
local MATRIX = {
  matrix = "none", smallmatrix = "none", pmatrix = '"("', bmatrix = '"["',
  Bmatrix = '"{"', vmatrix = '"|"', Vmatrix = '"||"',
}
local ALIGNED = {
  aligned = true, align = true, ["align*"] = true, split = true,
  gathered = true, gather = true, ["gather*"] = true, eqnarray = true,
  ["eqnarray*"] = true, alignedat = true,
}
local LEFT_DELIM = {
  ["("] = '"("', ["["] = '"["', ["\\{"] = '"{"', ["|"] = '"|"',
  ["\\|"] = '"||"', ["."] = "none",
}

-- Environments can sit inside cells, hence the depth count; returns
-- (name, body, start, end).
local function find_env(tex, init)
  local pos = init
  while true do
    local s, e, name = tex:find("\\begin%s*{([%a*]+)}", pos)
    if not s then
      return nil
    end
    if CASES[name] or MATRIX[name] or ALIGNED[name] or name == "array" then
      local depth, i = 1, e + 1
      while depth > 0 do
        local bs, be, bn = tex:find("\\begin%s*{([%a*]+)}", i)
        local es, ee, en = tex:find("\\end%s*{([%a*]+)}", i)
        if not es then
          return nil
        end
        if bs and bs < es then
          if bn == name then depth = depth + 1 end
          i = be + 1
        else
          if en == name then depth = depth - 1 end
          if depth == 0 then
            return name, tex:sub(e + 1, es - 1), s, ee
          end
          i = ee + 1
        end
      end
    end
    pos = e + 1
  end
end

-- Split on a separator at the outermost level (ignoring {...} and nested
-- environments).
local function split_top(s, sep)
  local parts, buf, depth, i, n = {}, {}, 0, 1, #s
  while i <= n do
    local c = s:sub(i, i)
    if c == "\\" then
      if sep == "\\\\" and s:sub(i + 1, i + 1) == "\\" and depth == 0 then
        table.insert(parts, table.concat(buf))
        buf = {}
        i = i + 2
        local opt = s:match("^%s*%[[^%]]*%]", i) -- \\[2pt]
        if opt then i = i + #opt end
      else
        local word = s:match("^\\(%a+)", i)
        if word == "begin" then depth = depth + 1 elseif word == "end" then depth = depth - 1 end
        table.insert(buf, s:sub(i, i + 1)) -- keep \x as is, including \{ \} \&
        i = i + 2
      end
    else
      if c == "{" then depth = depth + 1 elseif c == "}" then depth = depth - 1 end
      if c == sep and depth == 0 then
        table.insert(parts, table.concat(buf))
        buf = {}
      else
        table.insert(buf, c)
      end
      i = i + 1
    end
  end
  table.insert(parts, table.concat(buf))
  return parts
end

local convert

-- A TeX fragment without environments -> Typst, through the converter. nil
-- if it cannot be converted.
local function fragment(tex)
  if tex:match("^%s*$") then
    return ""
  end
  local out = pandoc.write(pandoc.Pandoc({ pandoc.Plain({ pandoc.Math("InlineMath", tex) }) }), "typst")
  out = out:gsub("^%s+", ""):gsub("%s+$", "")
  local inner = out:match("^%$(.*)%$$")
  if not inner or out:sub(1, 2) == "\\$" then
    return nil
  end
  inner = inner:gsub("^%s+", ""):gsub("%s+$", "")
  -- Decimal comma ({,} -> \text{,}): a "," string joined to both numbers,
  -- without Typst's punctuation space (Typst ignores spaces around ",").
  inner = inner:gsub('%s*upright%(","%)%s*', '","')
  return inner
end

local function rows_of(body)
  local rows = split_top(body, "\\\\")
  -- drop the empty last row left by a trailing \\
  while #rows > 0 and rows[#rows]:match("^%s*$") do
    table.remove(rows)
  end
  local out = {}
  for _, r in ipairs(rows) do
    local cells = {}
    for _, c in ipairs(split_top(r, "&")) do
      local t = convert(c)
      if t == nil then return nil end
      table.insert(cells, t == "" and '""' or t)
    end
    table.insert(out, cells)
  end
  return out
end

local function join_rows(rows, cell_sep, row_sep)
  local lines = {}
  for _, cells in ipairs(rows) do
    table.insert(lines, table.concat(cells, cell_sep))
  end
  return table.concat(lines, row_sep)
end

-- Returns Typst code, or nil on failure. Records in `flags` what was seen:
-- grid (cases/matrices, which fit in a line) and aligned (several rows
-- aligned on &).
local flags
function convert(tex)
  local name, body, s, e = find_env(tex, 1)
  if not name then
    return fragment(tex)
  end
  local before, after = tex:sub(1, s - 1), tex:sub(e + 1)
  local result

  if name == "array" then
    local spec
    spec, body = body:match("^%s*{([^}]*)}(.*)$")
    if not spec then return nil end
    local lm, rm
    local lstart, lstop, ltok = before:find("\\left%s*(\\?[{|]?[%(%[%.|]?)%s*$")
    local rstart, rstop, rtok = after:find("^%s*\\right%s*(\\?[}|]?[%)%]%.|]?)")
    if ltok and LEFT_DELIM[ltok] and rtok and rtok ~= "" then
      lm, rm = ltok, rtok
    end
    if lm and rm then
      before = before:sub(1, lstart - 1)
      after = after:sub(rstop + 1)
      if lm == "\\{" and rm == "." then
        name = "cases"
      else
        local d = LEFT_DELIM[lm] or "none"
        result = { kind = "mat", delim = d, align = spec:match("[lcr]") }
      end
    else
      result = { kind = "mat", delim = "none", align = spec:match("[lcr]") }
    end
    if name == "array" then
      name = "__mat"
    end
  end

  if name == "alignedat" then
    -- {n} is the column-pair count, not content.
    body = body:gsub("^%s*{%s*%d+%s*}", "", 1)
  end
  local rows = rows_of(body)
  if not rows then return nil end
  local code
  if CASES[name] then
    local args = {}
    for _, cells in ipairs(rows) do
      table.insert(args, table.concat(cells, " quad "))
    end
    code = "cases(" .. table.concat(args, ", ") .. ")"
    flags.grid = true
  elseif MATRIX[name] or name == "__mat" then
    local delim = MATRIX[name] or result.delim
    local al = ""
    if name == "__mat" and result.align and result.align ~= "c" then
      al = ", align: #" .. (result.align == "l" and "left" or "right")
    end
    local d = delim == "none" and "#none" or delim
    code = "mat(delim: " .. d .. al .. ", " .. join_rows(rows, ", ", "; ") .. ")"
    flags.grid = true
  else
    code = join_rows(rows, " & ", " \\ ")
    if #rows > 1 then flags.aligned = true end
  end

  local b = fragment(before)
  if b == nil then return nil end
  local a2 = convert(after) -- the rest may hold another environment
  if a2 == nil then return nil end
  local parts = {}
  if b ~= "" then table.insert(parts, b) end
  table.insert(parts, code)
  if a2 ~= "" then table.insert(parts, a2) end
  return table.concat(parts, " ")
end

function Math(el)
  -- {,} is the decimal comma in TeX; Typst treats "," as punctuation and adds
  -- a space ("0, 9"). Rewrite it as \text{,}; fragment() then gives the comma
  -- the "normal" class.
  local text, n = el.text:gsub("{,}", "\\text{,}")
  if n == 0 and not text:find("\\begin%s*{") then
    return nil
  end
  el = pandoc.Math(el.mathtype, text)
  flags = { grid = false, aligned = false }
  local ok, typ = pcall(convert, el.text)
  if not ok or not typ then
    io.stderr:write("fastmd: kept a math environment as converted by default: " .. el.text:sub(1, 60) .. "\n")
    return nil
  end
  if el.mathtype == "DisplayMath" then
    return pandoc.RawInline("typst", "$ " .. typ .. " $")
  end
  if flags.aligned then
    -- Rows aligned on & cannot sit in a line of text: use display math.
    return pandoc.RawInline("typst", "$ " .. typ .. " $")
  end
  if flags.grid then
    -- Systems and matrices at display size so fractions and scripts inside
    -- are not squeezed.
    return pandoc.RawInline("typst", "$display(" .. typ .. ")$")
  end
  return pandoc.RawInline("typst", "$" .. typ .. "$")
end
