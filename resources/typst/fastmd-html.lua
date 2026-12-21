-- fastmd-html.lua
-- Block-level HTML in Markdown, for FastMD's Professional PDF export. The
-- reader leaves each tag as a separate raw block with the text between them
-- already parsed, and the Typst writer drops the tags: a table came out as a
-- list of its words. This filter puts the pieces together as ordinary
-- elements: tables (header, footer, caption, merged cells, alignment), lists,
-- definition lists, quotes, headings, <details>, <figure>, <pre>, <hr>,
-- centered paragraphs.
--
-- It runs before fastmd-typst.lua, and only for documents that contain such
-- tags. Like that filter it sees one element at a time, so the first pass
-- records where each construct ends and the second collects its blocks.
-- Unclosed or misplaced tags lose no text: only complete constructs are
-- rebuilt, and unexpected content stays where it was.

local CAPTURE = {
  table = true, ul = true, ol = true, dl = true, details = true, blockquote = true, center = true,
  p = true, figure = true, h1 = true, h2 = true, h3 = true, h4 = true, h5 = true, h6 = true,
}

local function tag_of(el)
  if el.t ~= "RawBlock" or el.format ~= "html" then
    return nil
  end
  local slash, name = el.text:match("^%s*<(/?)(%a[%w]*)")
  if not name then return nil end
  return name:lower(), slash == "/", el.text
end

local ENTITY = { amp = "&", lt = "<", gt = ">", quot = '"', apos = "'", nbsp = "\u{a0}" }

local function decode(text)
  return (text:gsub("&(#?[%w]+);", function(name)
    if name:sub(1, 1) == "#" then
      local code = name:match("^#(%d+)$") or (name:match("^#[xX]%x+$") and "0" .. name:sub(2))
      code = tonumber(code)
      return code and code > 0 and code < 0x110000 and utf8.char(code) or nil
    end
    return ENTITY[name]
  end))
end

local function attr_of(tag, name)
  local value = tag:match("%s" .. name .. '%s*=%s*"([^"]*)"')
    or tag:match("%s" .. name .. "%s*=%s*'([^']*)'")
    or tag:match("%s" .. name .. "%s*=%s*([^%s\"'>]+)")
  return value and decode(value) or nil
end

local function align_of(tag)
  local align = attr_of(tag, "align") or (attr_of(tag, "style") or ""):match("text%-align%s*:%s*(%a+)")
  align = align and align:lower()
  return (align == "center" or align == "right" or align == "left") and align or nil
end

-- ---------------------------------------------------------------------------
-- Pass 1: which tag closes which
-- ---------------------------------------------------------------------------

local count = 0
local ends = {} -- number of an opening tag -> number of its closing tag
local open = {} -- tag name -> numbers of the tags still open

local survey = {
  traverse = "topdown",
  RawBlock = function(el)
    count = count + 1
    local name, closing = tag_of(el)
    if not CAPTURE[name] then return nil end
    open[name] = open[name] or {}
    if closing then
      local start = table.remove(open[name])
      if start then ends[start] = count end
    else
      table.insert(open[name], count)
    end
  end,
}

-- ---------------------------------------------------------------------------
-- The blocks of one construct as a tree
-- ---------------------------------------------------------------------------

-- Closing tags HTML lets an author leave out: an opening tag ends these, up
-- to the element that holds them.
local ENDS = {
  li = { li = true, p = true }, dt = { dt = true, dd = true, p = true }, dd = { dt = true, dd = true, p = true },
  tr = { tr = true, td = true, th = true, p = true, caption = true, colgroup = true },
  td = { td = true, th = true, p = true }, th = { td = true, th = true, p = true },
  thead = { tr = true, td = true, th = true, p = true, caption = true, colgroup = true, tbody = true, tfoot = true },
}
ENDS.tbody = { thead = true, tfoot = true, tbody = true }
ENDS.tfoot = { thead = true, tbody = true, tfoot = true }
for name in pairs(ENDS.thead) do
  ENDS.tbody[name], ENDS.tfoot[name] = true, true
end
local HOLDS = { table = true, ul = true, ol = true, dl = true }
local VOID = { hr = true, br = true, img = true, col = true, input = true, pre = true }

local function tree_of(blocks)
  local root = { name = "", tag = "", items = {} }
  local stack = { root }
  for _, el in ipairs(blocks) do
    local name, closing, text = tag_of(el)
    if not name or VOID[name] then
      table.insert(stack[#stack].items, el)
    elseif closing then
      for i = #stack, 2, -1 do
        if stack[i].name == name then
          for _ = i, #stack do table.remove(stack) end
          break
        elseif stack[i].name == "table" then
          break
        end
      end
    else
      while ENDS[name] and ENDS[name][stack[#stack].name] and not HOLDS[stack[#stack].name] do
        table.remove(stack)
      end
      local node = { name = name, tag = text, items = {} }
      table.insert(stack[#stack].items, node)
      table.insert(stack, node)
    end
  end
  return root
end

-- ---------------------------------------------------------------------------
-- Tree -> elements
-- ---------------------------------------------------------------------------

local content -- the blocks of a node

local function typst_block(code)
  return pandoc.RawBlock("typst", code)
end

local function inlines_of(node)
  return pandoc.utils.blocks_to_inlines(content(node), { pandoc.LineBreak() })
end

local function aligned(align, blocks)
  if align ~= "center" and align ~= "right" then
    return blocks
  end
  local out = pandoc.Blocks({ typst_block("#align(" .. align .. ")[") })
  out:extend(blocks)
  out:insert(typst_block("]"))
  return out
end

local ALIGN = { left = "AlignLeft", center = "AlignCenter", right = "AlignRight" }

local function span(tag, name)
  local n = tonumber(attr_of(tag, name) or "") or 1
  return math.floor(n)
end

-- { { cells = {node...}, align }, ... } of a table, by section.
local function rows_of(node)
  local head, body, foot, caption = {}, {}, {}, nil
  local extra = pandoc.Blocks({}) -- text outside the cells, which browsers move out too
  local function collect(parent, into)
    for _, item in ipairs(parent.items) do
      local name = item.items and item.name
      if name == "tr" then
        local row = { cells = {}, align = align_of(item.tag) or align_of(parent.tag) }
        for _, cell in ipairs(item.items) do
          if cell.items and (cell.name == "td" or cell.name == "th") then
            table.insert(row.cells, cell)
          else
            extra:extend(content({ items = { cell } }))
          end
        end
        if #row.cells > 0 then table.insert(into, row) end
      elseif name == "thead" then
        collect(item, head)
      elseif name == "tfoot" then
        collect(item, foot)
      elseif name == "tbody" then
        collect(item, body)
      elseif name == "caption" then
        caption = content(item)
      elseif name ~= "colgroup" and tag_of(item) ~= "col" then
        extra:extend(content({ items = { item } }))
      end
    end
  end
  collect(node, body)
  -- Without a <thead>, leading rows of <th> are the header.
  while #head < #body + #head and body[1] do
    for _, cell in ipairs(body[1].cells) do
      if cell.name ~= "th" then return head, body, foot, caption, extra end
    end
    table.insert(head, table.remove(body, 1))
  end
  return head, body, foot, caption, extra
end

-- Every row gets a cell for every column: Typst fills cells in order, so a
-- short row would pull up the next one.
local function section(rows, is_head, columns)
  local taken = {} -- column -> rows still covered by a cell from above
  local out = {}
  for index, row in ipairs(rows) do
    local cells, column = {}, 1
    local function skip()
      while (taken[column] or 0) > 0 do column = column + 1 end
    end
    for _, node in ipairs(row.cells) do
      skip()
      local width = math.max(1, math.min(span(node.tag, "colspan"), 1000))
      local room = 1
      while room < width and (taken[column + room] or 0) == 0 do room = room + 1 end
      if columns then width = math.min(room, columns - column + 1) else width = room end
      local left = #rows - index + 1
      local height = span(node.tag, "rowspan")
      height = height == 0 and left or math.max(1, math.min(height, left))
      for c = column, column + width - 1 do taken[c] = height end
      if columns then
        local blocks = content(node)
        if node.name == "th" and not is_head then
          for i, block in ipairs(blocks) do
            if block.t == "Plain" or block.t == "Para" then
              block.content = { pandoc.Strong(block.content) }
              blocks[i] = block
            end
          end
        end
        local align = align_of(node.tag) or row.align
        table.insert(cells, pandoc.Cell(blocks, align and ALIGN[align] or "AlignDefault", height, width))
      end
      column = column + width
    end
    if columns then
      for c = column, columns do
        if (taken[c] or 0) == 0 then
          table.insert(cells, pandoc.Cell({}))
          taken[c] = 1
        end
      end
      out[index] = pandoc.Row(cells)
    end
    for c, n in pairs(taken) do
      out.columns = math.max(out.columns or 0, c)
      taken[c] = n - 1
    end
  end
  return out
end

local build = {}

function build.table(node)
  local head, body, foot, caption, extra = rows_of(node)
  local columns = 0
  for _, rows in ipairs({ head, body, foot }) do
    columns = math.max(columns, section(rows, false).columns or 0)
  end
  if columns == 0 then
    if caption then extra:extend(caption) end
    return extra
  end
  local specs = {}
  for i = 1, columns do specs[i] = { "AlignLeft" } end
  local plain_row = function(rows, is_head)
    local out = section(rows, is_head, columns)
    out.columns = nil
    return out
  end
  local out = extra
  -- Templates style row 0 as the header. Say so when the table has none, or
  -- has several.
  if #head == 0 then
    out:insert(typst_block('#[\n#set table(fill: none)\n#show table.cell.where(y: 0): set text(weight: "regular")'))
  elseif #head > 1 then
    out:insert(typst_block("#context {\nlet head = table.fill\n"
      .. "set table(fill: (x, y) => if type(head) == function { head(x, calc.max(0, y - " .. #head - 1 .. ")) } else { head })\n"
      .. "show table.cell: it => if it.y > 0 and it.y < " .. #head .. ' { set text(weight: "semibold"); it } else { it }\n['))
  end
  out:insert(pandoc.Table({ long = caption or {} }, specs, pandoc.TableHead(plain_row(head, true)),
    { { attr = pandoc.Attr(), body = plain_row(body), head = {}, row_head_columns = 0 } },
    pandoc.TableFoot(plain_row(foot, true))))
  if #head == 0 then
    out:insert(typst_block("]"))
  elseif #head > 1 then
    out:insert(typst_block("]\n}"))
  end
  return out
end

local function list_items(node)
  local items = {}
  for _, item in ipairs(node.items) do
    if item.items and item.name == "li" then
      table.insert(items, content(item))
    else
      local blocks = content({ items = { item } })
      if #blocks > 0 then
        -- A nested list written directly inside the list, or stray text.
        if #items == 0 then table.insert(items, pandoc.Blocks({})) end
        items[#items]:extend(blocks)
      end
    end
  end
  return items
end

function build.ul(node)
  local items = list_items(node)
  return pandoc.Blocks(#items > 0 and { pandoc.BulletList(items) } or {})
end

local STYLE = { a = "LowerAlpha", A = "UpperAlpha", i = "LowerRoman", I = "UpperRoman" }

function build.ol(node)
  local items = list_items(node)
  if #items == 0 then return pandoc.Blocks({}) end
  local start = math.max(0, span(node.tag, "start"))
  return pandoc.Blocks({ pandoc.OrderedList(items,
    pandoc.ListAttributes(start, STYLE[attr_of(node.tag, "type") or ""] or "Decimal", "Period")) })
end

function build.dl(node)
  local groups, blocks = {}, pandoc.Blocks({})
  local function collect(parent)
    for _, item in ipairs(parent.items) do
      local group = groups[#groups]
      if item.items and item.name == "div" then
        collect(item)
      elseif item.items and item.name == "dt" then
        if group and #group[2] == 0 then
          group[1]:insert(pandoc.LineBreak()) -- several terms, one definition
          group[1]:extend(inlines_of(item))
        else
          table.insert(groups, { inlines_of(item), {} })
        end
      elseif item.items and item.name == "dd" and group then
        table.insert(group[2], content(item))
      else
        blocks:extend(content({ items = { item } }))
      end
    end
  end
  collect(node)
  if #groups > 0 then
    for _, group in ipairs(groups) do
      if #group[2] == 0 then group[2] = { pandoc.Blocks({}) } end
    end
    blocks:insert(pandoc.DefinitionList(groups))
  end
  return blocks
end

function build.blockquote(node)
  return pandoc.Blocks({ pandoc.BlockQuote(content(node)) })
end

function build.p(node)
  local blocks = content(node)
  for i, block in ipairs(blocks) do
    if block.t == "Plain" then blocks[i] = pandoc.Para(block.content) end
  end
  return aligned(align_of(node.tag), blocks)
end

function build.center(node)
  return aligned("center", content(node))
end

function build.details(node)
  local out = pandoc.Blocks({})
  for _, item in ipairs(node.items) do
    if item.items and item.name == "summary" then
      out:insert(pandoc.Para({ pandoc.Strong(inlines_of(item)) }))
    else
      out:extend(content({ items = { item } }))
    end
  end
  return out
end

-- <figure> holding one image: its caption is the image's.
function build.figure(node)
  local caption
  local rest = { items = {} }
  for _, item in ipairs(node.items) do
    if item.items and item.name == "figcaption" then
      caption = inlines_of(item)
    else
      table.insert(rest.items, item)
    end
  end
  local blocks = content(rest)
  if not caption then return blocks end
  local image = #blocks == 1 and blocks[1]
  local only = image and (image.t == "Plain" or image.t == "Para") and #image.content == 1 and image.content[1]
  local source = image and image.t == "RawBlock" and image.text or only and only.t == "RawInline" and only.text
  if source and source:match("^%s*<[iI][mM][gG]%s") then
    local text = pandoc.utils.stringify(caption):gsub("&", "&amp;"):gsub('"', "&quot;")
    source = source:gsub('%salt%s*=%s*"[^"]*"', ""):gsub("%salt%s*=%s*'[^']*'", "")
    return pandoc.Blocks({ pandoc.Plain({ pandoc.RawInline("html",
      (source:gsub("^%s*<%a+", function(tag) return tag .. ' alt="' .. text .. '"' end))) }) })
  end
  blocks:extend(aligned("center", pandoc.Blocks({ pandoc.Para({ pandoc.Emph(caption) }) })))
  return blocks
end

for level = 1, 6 do
  build["h" .. level] = function(node)
    local id = attr_of(node.tag, "id")
    return aligned(align_of(node.tag), pandoc.Blocks({
      pandoc.Header(level, inlines_of(node), pandoc.Attr(id or "")) }))
  end
end

local function pre(text)
  local inner = text:match("^%s*<[pP][rR][eE][^>]*>\r?\n?(.*)</[pP][rR][eE]%s*>%s*$")
  if not inner then return nil end
  local language = inner:match("^%s*<code[^>]*class%s*=%s*[\"'][^\"']*language%-([%w%-_+#]+)")
  local code = decode((inner:gsub("<[bB][rR]%s*/?>", "\n"):gsub("</?%a[^>]*>", "")))
  return pandoc.CodeBlock((code:gsub("%s+$", "")), pandoc.Attr("", language and { language } or {}))
end

local function single(el)
  local name = tag_of(el)
  if name == "hr" then
    return pandoc.HorizontalRule()
  elseif name == "pre" then
    return pre(el.text)
  end
  return nil
end

function content(node)
  local out = pandoc.Blocks({})
  for _, item in ipairs(node.items) do
    if not item.items then
      out:insert(single(item) or item)
    elseif build[item.name] then
      out:extend(build[item.name](item))
    else
      out:extend(content(item))
    end
  end
  return out
end

-- ---------------------------------------------------------------------------
-- Pass 2: collect and replace
-- ---------------------------------------------------------------------------

local captured, stop
local position = 0 -- counts like `count` in pass 1

local function count_inside(el)
  el:walk({ RawBlock = function() position = position + 1 end })
end

local function capture(el)
  if captured then
    if el.t ~= "HorizontalRule" and el.t ~= "CodeBlock" then count_inside(el) end
    table.insert(captured, el)
    return {}, false
  end
  return nil
end

local main = {
  traverse = "topdown",
  Block = capture,
  RawBlock = function(el)
    position = position + 1
    if captured then
      table.insert(captured, el)
      if position < stop then
        return {}, false
      end
      local blocks = content(tree_of(captured))
      captured = nil
      return blocks, false
    end
    if ends[position] then
      captured, stop = { el }, ends[position]
      return {}, false
    end
    return single(el)
  end,
}

return { survey, main }
