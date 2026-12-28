-- Turns Weavon's document tree into Markdown that FastMD renders and edits.
-- The imported file is untrusted.
local dropped = 0

-- Returns the URL to write, or nil when it must not survive the import.
local function safe(url, schemes, rooted)
  url = url:gsub('\\', '/')
  local probe = url:gsub('%%(%x%x)', function(h) return string.char(tonumber(h, 16)) end)
  probe = probe:gsub('\\', '/'):gsub('[%c ]', ''):lower()
  -- MD4C decodes entities in destinations, which could assemble a scheme.
  if probe:match('&#?%w+;') then return nil end
  local scheme = probe:match('^(%a[%w+.-]*):')
  if scheme then return schemes[scheme] and url or nil end
  if probe:match(rooted) then return nil end
  return url
end

local linkSchemes = { http = true, https = true, mailto = true, ftp = true }
local imageSchemes = { http = true, https = true }

local function Link(link)
  local target = safe(link.target, linkSchemes, '^//')
  if not target then return link.content end
  link.target = target
  return link
end

local function Image(image)
  local src = not pandoc.mediabag.lookup(image.src) and safe(image.src, imageSchemes, '^/')
  if not src then
    dropped = dropped + 1
    return image.caption
  end
  image.src = src
  return image
end

-- A pipe table holds one line of inline content per cell. Tables whose cells
-- hold more than paragraphs (page layout, code, lists) are unrolled into their
-- blocks, so nothing is lost to a "[TABLE]" placeholder.
local function Table(tbl)
  local simple = pandoc.utils.to_simple_table(tbl)
  local rows = { simple.headers }
  for _, row in ipairs(simple.rows) do rows[#rows + 1] = row end

  local complex = false
  local function mark() complex = true end
  for _, row in ipairs(rows) do
    for _, cell in ipairs(row) do
      pandoc.Blocks(cell):walk { Table = mark, CodeBlock = mark, Header = mark,
                                 BulletList = mark, OrderedList = mark }
    end
  end

  if complex then
    local blocks = pandoc.Blocks {}
    if #simple.caption > 0 then blocks:insert(pandoc.Para(simple.caption)) end
    for _, row in ipairs(rows) do
      for _, cell in ipairs(row) do blocks:extend(cell) end
    end
    return blocks
  end

  local function space() return pandoc.Space() end
  for _, row in ipairs(rows) do
    for i, cell in ipairs(row) do
      if #cell > 0 then
        local blocks = pandoc.Blocks(cell):walk { LineBreak = space, SoftBreak = space }
        row[i] = { pandoc.Plain(pandoc.utils.blocks_to_inlines(blocks, { pandoc.Space() })) }
      end
    end
  end
  return pandoc.utils.from_simple_table(simple)
end

local function Math(math)
  math.text = math.text:gsub('\\label%s*{[^}]*}', '')
  return math
end

local function Pandoc(doc)
  local title = doc.meta.title
  local hasHeading = false
  doc.blocks:walk { Header = function(h) if h.level == 1 then hasHeading = true end end }
  if title and not hasHeading then
    local text = pandoc.utils.stringify(title)
    if text ~= '' then doc.blocks:insert(1, pandoc.Header(1, pandoc.Str(text))) end
  end
  io.stderr:write(string.format('fastmd-images:%d\n', dropped))
  return doc
end

local function none() return {} end

return { {
  Link = Link, Image = Image, Table = Table, Math = Math,
  Div = function(div) return div.content end,
  Span = function(span) return span.content end,
  RawInline = none, RawBlock = none,
}, { Pandoc = Pandoc } }
