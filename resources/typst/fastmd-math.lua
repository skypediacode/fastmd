-- fastmd-math.lua
-- TeX math to native Typst for FastMD's Professional PDF export. Loaded by
-- fastmd-typst.lua when a document has its first formula.
--
-- The converter handles ordinary formulas well but gives up on the whole
-- formula at the first command it does not know, and drops or misplaces some
-- it does. KaTeX (the preview and Standard PDF) knows more. This module
--   1. rewrites those commands: aliases become TeX the converter knows,
--      others become native Typst, carried through the converter as a slot
--      (\text{zq1q}) that is filled in afterwards;
--   2. converts multi-line environments (cases, array, matrix, aligned...);
--   3. hands every remaining fragment to the converter.
-- Chemistry (\ce, \pu) is in fastmd-chemistry.lua, loaded when first used.

local M = {}

local script_dir = pandoc.path.directory(PANDOC_SCRIPT_FILE)

-- Typst string literal: double quotes, with \ and " escaped.
local function typst_str(s)
  return '"' .. s:gsub("\\", "\\\\"):gsub('"', '\\"'):gsub("[\r\n]+", " ") .. '"'
end

-- ---------------------------------------------------------------------------
-- Reading TeX
-- ---------------------------------------------------------------------------

-- The content of the {...} or [...] opening at `i`, and the index after it.
local function group(tex, i)
  local open = tex:sub(i, i)
  local close = open == "{" and "}" or "]"
  local depth, j = 0, i
  while true do
    j = tex:find("[\\{}%]]", j)
    if not j then return nil end
    local c = tex:sub(j, j)
    if c == "\\" then
      j = j + 1
    elseif c == "{" then
      depth = depth + 1
    elseif c == close and depth == (open == "{" and 1 or 0) then
      return tex:sub(i + 1, j - 1), j + 1
    elseif c == "}" then
      depth = depth - 1
    end
    j = j + 1
  end
end

-- One argument: a group, a command, or a single character.
local function argument(tex, i)
  i = tex:match("^%s*()", i)
  if tex:sub(i, i) == "{" then
    local content, stop = group(tex, i)
    if content then return content, stop end
  end
  local token = tex:match("^\\%a+", i) or tex:match("^\\.", i) or tex:match("^[\0-\127\194-\244][\128-\191]*", i)
  if not token then error("missing argument") end
  return token, i + #token
end

local function option(tex, i)
  local at = tex:match("^%s*()%[", i)
  if at then
    local content, stop = group(tex, at)
    if content then return content, stop end
  end
  return nil, i
end

-- What a switch such as \displaystyle or \color applies to: the rest of its
-- group, cell or row.
local function remainder(tex, i)
  local depth, j = 0, i
  while true do
    j = tex:find("[\\{}&]", j)
    if not j then return tex:sub(i), #tex + 1 end
    local c = tex:sub(j, j)
    if c == "\\" then
      local word = tex:match("^%a+", j + 1)
      if word == "begin" or word == "left" then
        depth = depth + 1
      elseif word == "end" or word == "right" then
        if depth == 0 then return tex:sub(i, j - 1), j end
        depth = depth - 1
      elseif not word and tex:sub(j + 1, j + 1) == "\\" and depth == 0 then
        return tex:sub(i, j - 1), j
      end
      j = j + 1 + math.max(1, word and #word or 1)
    else
      if c == "{" then
        depth = depth + 1
      elseif c == "}" then
        if depth == 0 then return tex:sub(i, j - 1), j end
        depth = depth - 1
      elseif depth == 0 then
        return tex:sub(i, j - 1), j
      end
      j = j + 1
    end
  end
end

-- ---------------------------------------------------------------------------
-- Commands
-- ---------------------------------------------------------------------------

local slots = {}
local display = false -- the formula being converted is a display formula

local function slot(code)
  slots[#slots + 1] = code
  return "\\text{zq" .. #slots .. "q}"
end

local function fill(code)
  local function value(n) return slots[tonumber(n)] end
  code = code:gsub('upright%("zq(%d+)q"%)', value):gsub('"zq(%d+)q"', value)
  if code:find("zq%d+q") then error("lost slot") end
  return code
end

-- TeX -> Typst math, or an error.
local function typst(tex)
  local code = M.convert(tex)
  if not code then error("not converted") end
  return code == "" and '""' or code
end

local COLORS = {
  red = "ff0000", green = "008000", blue = "0000ff", cyan = "00ffff", magenta = "ff00ff",
  yellow = "ffff00", black = "000000", white = "ffffff", gray = "808080", grey = "808080",
  orange = "ffa500", purple = "800080", brown = "a52a2a", pink = "ffc0cb", teal = "008080",
  violet = "ee82ee", lime = "00ff00", olive = "808000", navy = "000080", maroon = "800000",
  silver = "c0c0c0", gold = "ffd700", crimson = "dc143c", tomato = "ff6347", salmon = "fa8072",
  coral = "ff7f50", indigo = "4b0082", turquoise = "40e0d0", darkred = "8b0000",
  darkgreen = "006400", darkblue = "00008b", darkorange = "ff8c00", lightgray = "d3d3d3",
  lightgrey = "d3d3d3", darkgray = "a9a9a9", darkgrey = "a9a9a9", lightblue = "add8e6",
  lightgreen = "90ee90", royalblue = "4169e1", steelblue = "4682b4", firebrick = "b22222",
  forestgreen = "228b22", dodgerblue = "1e90ff", hotpink = "ff69b4", chocolate = "d2691e",
}

-- A CSS color as Typst code, or nil when it is not a plain one.
function M.color(name)
  name = name:match("^%s*(.-)%s*$"):lower()
  local hex = COLORS[name] or name:match("^#(%x+)$")
  if hex and (#hex == 3 or #hex == 4 or #hex == 6 or #hex == 8) then
    return 'rgb("#' .. hex .. '")'
  end
  local r, g, b = name:match("^rgba?%(%s*(%d+)%s*[, ]%s*(%d+)%s*[, ]%s*(%d+)")
  if r and tonumber(r) < 256 and tonumber(g) < 256 and tonumber(b) < 256 then
    return string.format("rgb(%d, %d, %d)", r, g, b)
  end
  return nil
end

local function colored(name, tex)
  local fill_code = M.color(name)
  if not fill_code then return "{" .. M.expand(tex) .. "}" end
  return slot("#text(fill: " .. fill_code .. ")[$" .. typst(tex) .. "$]")
end

-- "1.5em", "-3pt", "18mu" as a Typst length.
local UNIT = { em = { 1, "em" }, ex = { 0.43, "em" }, mu = { 1 / 18, "em" }, pt = { 1, "pt" },
               px = { 0.75, "pt" }, mm = { 1, "mm" }, cm = { 1, "cm" }, ["in"] = { 1, "in" } }

local function length(text)
  local number, unit = text:match("^%s*([%+%-]?%s*%d*%.?%d*)%s*(%a%a)%s*$")
  number = number and tonumber((number:gsub("[%s%+]", "")))
  if not number or not UNIT[unit] then error("bad length") end
  return string.format("%.3f%s", number * UNIT[unit][1], UNIT[unit][2])
end

local ALIAS = {
  R = "\\mathbb{R}", N = "\\mathbb{N}", Z = "\\mathbb{Z}", Q = "\\mathbb{Q}", C = "\\mathbb{C}",
  Reals = "\\mathbb{R}", reals = "\\mathbb{R}", natnums = "\\mathbb{N}", cnums = "\\mathbb{C}",
  Complex = "\\mathbb{C}", degree = "^{\\circ}", S = "\\text{§}", P = "\\text{¶}", copyright = "\\text{©}",
  empty = "\\emptyset", exist = "\\exists", isin = "\\in", sub = "\\subset", sube = "\\subseteq",
  supe = "\\supseteq", alef = "\\aleph", alefsym = "\\aleph", bull = "\\bullet", plusmn = "\\pm",
  sdot = "\\cdot", infin = "\\infty", image = "\\Im", real = "\\Re", weierp = "\\wp",
  thetasym = "\\vartheta", larr = "\\leftarrow", rarr = "\\rightarrow", harr = "\\leftrightarrow",
  uarr = "\\uparrow", darr = "\\downarrow", lArr = "\\Leftarrow", rArr = "\\Rightarrow",
  hArr = "\\Leftrightarrow", Larr = "\\Leftarrow", Rarr = "\\Rightarrow", Harr = "\\Leftrightarrow",
  ["and"] = "\\land", ["or"] = "\\lor", lang = "\\langle", rang = "\\rangle", ang = "\\angle",
  bmod = "\\;\\text{mod}\\;", ldotp = ".", diagup = "/", diagdown = "\\backslash", relax = "", notag = "",
  vcentcolon = ":", dblcolon = "::", TeX = "\\text{TeX}", LaTeX = "\\text{LaTeX}", KaTeX = "\\text{KaTeX}",
  tiny = "", scriptsize = "", footnotesize = "", small = "", normalsize = "", large = "", Large = "",
  LARGE = "", huge = "", Huge = "",
  varlimsup = "\\overline{\\lim}", varliminf = "\\underline{\\lim}",
}
for _, name in ipairs({ "tg", "ctg", "cotg", "cosec", "arctg", "arcctg", "sh", "ch", "cth", "th" }) do
  ALIAS[name] = "\\operatorname{" .. name .. "}"
end
for name, text in pairs({ argmax = "arg\\,max", argmin = "arg\\,min", plim = "plim", injlim = "inj\\,lim",
                          projlim = "proj\\,lim", varinjlim = "lim", varprojlim = "lim" }) do
  ALIAS[name] = "\\operatorname*{" .. text .. "}"
end

-- Handlers get the formula and the index after the command. They return TeX
-- (usually a slot) and the index to go on from.
local COMMAND = {}

-- Old-style font switches apply to the rest of the group.
for name, font in pairs({ rm = "mathrm", bf = "mathbf", it = "mathit", cal = "mathcal", sf = "mathsf",
                          tt = "mathtt", frak = "mathfrak" }) do
  COMMAND[name] = function(tex, i)
    local rest, stop = remainder(tex, i)
    if not rest:match("%S") then return "", stop end
    return "\\" .. font .. "{" .. M.expand(rest) .. "}", stop
  end
end

-- Weavon drops these, so \displaystyle\sum in a sentence came out small.
for name, func in pairs({ displaystyle = "display", textstyle = "inline", scriptstyle = "script",
                          scriptscriptstyle = "sscript" }) do
  COMMAND[name] = function(tex, i)
    local rest, stop = remainder(tex, i)
    if not rest:match("%S") then return "", stop end
    if M.has_rows(rest) then return " " .. M.expand(rest), stop end
    return slot(func .. "(" .. typst(rest) .. ")"), stop
  end
end

local function wrapper(count, build)
  return function(tex, i)
    local args = {}
    for k = 1, count do args[k], i = argument(tex, i) end
    return build(table.unpack(args)), i
  end
end

local function native(name)
  return wrapper(1, function(x) return slot(name .. "(" .. typst(x) .. ")") end)
end

COMMAND.dfrac = wrapper(2, function(a, b)
  return slot("display(frac(" .. typst(a) .. ", " .. typst(b) .. "))")
end)
COMMAND.cfrac = function(tex, i)
  local _, after = option(tex, i)
  return COMMAND.dfrac(tex, after)
end
COMMAND.tfrac = wrapper(2, function(a, b)
  return slot("inline(frac(" .. typst(a) .. ", " .. typst(b) .. "))")
end)
-- The converter writes a/(b/c) without the brackets, which reads as (a/b)/c.
COMMAND.frac = function(tex, i)
  local a, middle = argument(tex, i)
  local b, stop = argument(tex, middle)
  if not b:match("^%s*\\[dtc]?frac") then return "\\frac{" .. M.expand(a) .. "}{" .. M.expand(b) .. "}", stop end
  return slot("frac(" .. typst(a) .. ", " .. typst(b) .. ")"), stop
end
COMMAND.dbinom = wrapper(2, function(a, b)
  return slot("display(binom(" .. typst(a) .. ", " .. typst(b) .. "))")
end)
COMMAND.tbinom = wrapper(2, function(a, b)
  return slot("inline(binom(" .. typst(a) .. ", " .. typst(b) .. "))")
end)

-- Placed above or below the symbol, not beside it.
COMMAND.overset = wrapper(2, function(a, b)
  return slot("attach(limits(" .. typst(b) .. "), t: " .. typst(a) .. ")")
end)
COMMAND.stackrel = COMMAND.overset
COMMAND.underset = wrapper(2, function(a, b)
  return slot("attach(limits(" .. typst(b) .. "), b: " .. typst(a) .. ")")
end)
COMMAND.overparen = native("overparen")
COMMAND.wideparen = COMMAND.overparen
COMMAND.overgroup = COMMAND.overparen
COMMAND.underparen = native("underparen")
COMMAND.undergroup = COMMAND.underparen
COMMAND.overbracket = native("overbracket")
COMMAND.underbracket = native("underbracket")

COMMAND.operatorname = function(tex, i)
  local star = tex:match("^%s*%*()", i)
  local name, stop = argument(tex, star or i)
  local text = name:gsub("\\[,;: ]", "\u{2009}"):gsub("[{}]", "")
  local code = text:find("\\", 1, true) and "upright(" .. typst(name) .. ")" or typst_str(text)
  return slot("op(" .. code .. (star and ", limits: #true" or "") .. ")"), stop
end
COMMAND.mathop = function(tex, i)
  local body, stop = argument(tex, i)
  local limits = tex:match("^%s*\\limits()", stop)
  return slot("op(" .. typst(body) .. (limits and ", limits: #true" or "") .. ")"), limits or stop
end

for name, symbol in pairs({
  xrightarrow = "arrow.r", xleftarrow = "arrow.l", xleftrightarrow = "arrow.l.r",
  xRightarrow = "arrow.r.double", xLeftarrow = "arrow.l.double", xLeftrightarrow = "arrow.l.r.double",
  xmapsto = "arrow.r.bar", xhookrightarrow = "arrow.r.hook", xhookleftarrow = "arrow.l.hook",
  xtwoheadrightarrow = "arrow.r.twohead", xtwoheadleftarrow = "arrow.l.twohead",
  xrightharpoonup = "harpoon.rt", xrightharpoondown = "harpoon.rb", xleftharpoonup = "harpoon.lt",
  xleftharpoondown = "harpoon.lb", xrightleftharpoons = "harpoons.rtlb", xleftrightharpoons = "harpoons.ltrb",
  xtofrom = "arrows.rl", xrightleftarrows = "arrows.rl", xlongequal = "eq",
}) do
  COMMAND[name] = function(tex, i)
    local below, above
    below, i = option(tex, i)
    above, i = argument(tex, i)
    return slot("attach(limits(stretch(" .. symbol .. ", size: #(100% + 1.2em)))"
      .. (above:match("%S") and ", t: " .. typst(above) or "")
      .. (below and below:match("%S") and ", b: " .. typst(below) or "") .. ")"), i
  end
end

local function rewrite(pattern)
  return wrapper(1, function(x)
    x = M.expand(x)
    return (pattern:gsub("#", function() return x end))
  end)
end
COMMAND.bra = rewrite("\\left\\langle #\\right|")
COMMAND.ket = rewrite("\\left|#\\right\\rangle ")
COMMAND.braket = rewrite("\\left\\langle #\\right\\rangle ")
COMMAND.Bra, COMMAND.Ket, COMMAND.Braket = COMMAND.bra, COMMAND.ket, COMMAND.braket
COMMAND.set = wrapper(1, function(x)
  return "\\left\\{" .. M.expand(x):gsub("|", "\\;\\middle|\\;", 1) .. "\\right\\}"
end)
COMMAND.Set = COMMAND.set
COMMAND.angl = rewrite("\\left.\\overline{#}\\right|")
-- Typst scales a bracket only with its natural partner; \left\{...\right. and
-- the like need an explicit lr().
local DELIM = {
  ["("] = "\\(", [")"] = "\\)", ["["] = "\\[", ["]"] = "\\]", ["\\{"] = "\\{", ["\\}"] = "\\}",
  ["\\lbrace"] = "\\{", ["\\rbrace"] = "\\}", ["\\lbrack"] = "\\[", ["\\rbrack"] = "\\]",
  ["|"] = "|", ["\\vert"] = "|", ["\\lvert"] = "|", ["\\rvert"] = "|", ["\\|"] = "‖", ["\\Vert"] = "‖",
  ["\\lVert"] = "‖", ["\\rVert"] = "‖", ["\\langle"] = "⟨", ["\\rangle"] = "⟩", ["<"] = "⟨", [">"] = "⟩",
  ["\\lfloor"] = "⌊", ["\\rfloor"] = "⌋", ["\\lceil"] = "⌈", ["\\rceil"] = "⌉", ["/"] = "\\/", ["."] = "",
}
local PARTNER = { ["\\("] = "\\)", ["\\["] = "\\]", ["\\{"] = "\\}", ["|"] = "|", ["‖"] = "‖", ["⟨"] = "⟩",
                  ["⌊"] = "⌋", ["⌈"] = "⌉" }

COMMAND.left = function(tex, i)
  local open, start = argument(tex, i)
  local depth, j = 1, start
  while depth > 0 do
    local at, stop, word = tex:find("\\(%a+)", j)
    if not at then return "\\left", i end
    if word == "left" then depth = depth + 1 elseif word == "right" then depth = depth - 1 end
    if depth == 0 then
      local close, after = argument(tex, stop + 1)
      local l, r = DELIM[open], DELIM[close]
      local body = tex:sub(start, at - 1)
      if not l or not r or (l ~= "" and PARTNER[l] == r) or body:match("^%s*\\begin%s*{d?array}") then
        return "\\left", i
      end
      return slot("lr(" .. l .. " " .. typst(body) .. " " .. r .. ")"), after
    end
    j = stop + 1
  end
end

COMMAND.angln = function(_, i) return M.expand("\\angl{n}"), i end
COMMAND.verb = function(tex, i)
  local star, mark = tex:match("^(%*?)([^%s%a])", i)
  local text, stop
  if mark then text, stop = tex:match("^([^" .. "%" .. mark .. "]*)" .. "%" .. mark .. "()", i + #star + 1) end
  if not text then error("bad \\verb") end
  return slot("#raw(" .. typst_str(text) .. ")"), stop
end
COMMAND.phase = rewrite("\\angle{#}")

COMMAND.color = function(tex, i)
  local name
  name, i = argument(tex, i)
  local rest, stop = remainder(tex, i)
  if M.has_rows(rest) then return M.expand(rest), stop end
  return rest:match("%S") and colored(name, rest) or "", stop
end
COMMAND.textcolor = wrapper(2, colored)

local function boxed(options, code)
  return slot("#box(" .. options .. "inset: 3pt, baseline: 3pt)[$" .. code .. "$]")
end
COMMAND.boxed = wrapper(1, function(x) return boxed("stroke: 0.5pt, ", "display(" .. typst(x) .. ")") end)
COMMAND.fbox = wrapper(1, function(x) return boxed("stroke: 0.5pt, ", typst("\\text{" .. x .. "}")) end)
COMMAND.colorbox = wrapper(2, function(color, x)
  local fill_code = M.color(color)
  return boxed(fill_code and "fill: " .. fill_code .. ", " or "", typst("\\text{" .. x .. "}"))
end)
COMMAND.fcolorbox = wrapper(3, function(border, color, x)
  local fill_code = M.color(color)
  return boxed((fill_code and "fill: " .. fill_code .. ", " or "")
    .. "stroke: 0.5pt + " .. (M.color(border) or "black") .. ", ", typst("\\text{" .. x .. "}"))
end)
COMMAND.sout = wrapper(1, function(x) return slot("cancel(" .. typst(x) .. ", angle: #90deg)") end)

COMMAND.hphantom = wrapper(1, function(x) return slot("#box(height: 0pt)[#hide[$" .. typst(x) .. "$]]") end)
COMMAND.vphantom = wrapper(1, function(x) return slot("#box(width: 0pt)[#hide[$" .. typst(x) .. "$]]") end)
COMMAND.smash = function(tex, i)
  local _, after = option(tex, i)
  local x, stop = argument(tex, after)
  return "{" .. M.expand(x) .. "}", stop
end
for name, align in pairs({ mathrlap = "left", mathllap = "right", mathclap = "center", rlap = "left",
                           llap = "right", clap = "center" }) do
  COMMAND[name] = wrapper(1, function(x)
    return slot("#box(width: 0pt)[#align(" .. align .. ")[#box[$" .. typst(x) .. "$]]]")
  end)
end

COMMAND.href = wrapper(2, function(url, x)
  return slot("#link(" .. typst_str(url:gsub("\\([%%#&_{}~])", "%1")) .. ")[$" .. typst(x) .. "$]")
end)
COMMAND.url = wrapper(1, function(url)
  return slot("#link(" .. typst_str(url:gsub("\\([%%#&_{}~])", "%1")) .. ")")
end)
for _, name in ipairs({ "htmlClass", "htmlId", "htmlStyle", "htmlData" }) do
  COMMAND[name] = wrapper(2, function(_, x) return "{" .. M.expand(x) .. "}" end)
end
COMMAND.raisebox = wrapper(2, function(by, x)
  return slot("#box(baseline: -(" .. length(by) .. "))[$" .. typst("\\text{" .. x .. "}") .. "$]")
end)
COMMAND.rule = function(tex, i)
  local _, w, h
  _, i = option(tex, i)
  w, i = argument(tex, i)
  h, i = argument(tex, i)
  return slot("#box(width: " .. length(w) .. ", height: " .. length(h) .. ", fill: black)"), i
end
for _, name in ipairs({ "kern", "mkern", "hskip", "mskip" }) do
  COMMAND[name] = function(tex, i)
    local size, stop = tex:match("^%s*([%+%-]?%d*%.?%d+%s*%a%a)()", i)
    if not size then error("bad length") end
    return slot("#h(" .. length(size) .. ")"), stop
  end
end
COMMAND.mathchoice = wrapper(4, function(d, t) return "{" .. M.expand(display and d or t) .. "}" end)

-- \def\f#1{...} is \newcommand, which the converter understands.
COMMAND.def = function(tex, i)
  local name, params, stop = tex:match("^%s*(\\%a+)%s*([#%d]*)()", i)
  if not name then error("bad definition") end
  local body
  body, stop = group(tex, stop)
  if not body then error("bad definition") end
  local count = select(2, params:gsub("#", ""))
  return "\\newcommand{" .. name .. "}" .. (count > 0 and "[" .. count .. "]" or "") .. "{" .. body .. "}", stop
end
COMMAND.gdef = COMMAND.def

local chemistry
for _, name in ipairs({ "ce", "pu" }) do
  COMMAND[name] = function(tex, i)
    chemistry = chemistry or dofile(pandoc.path.join({ script_dir, "fastmd-chemistry.lua" }))(typst)
    local source, stop = argument(tex, i)
    return slot(chemistry[name](source)), stop
  end
end

-- Text arguments are copied, not searched for commands.
local TEXT = { text = true, textrm = true, textbf = true, textit = true, texttt = true, textsf = true,
               textnormal = true, mbox = true, hbox = true, textup = true, textmd = true,
               begin = true, ["end"] = true, label = true, newcommand = true, renewcommand = true }
local BIG = { sum = true, prod = true, coprod = true, int = true, iint = true, iiint = true, oint = true,
              bigcup = true, bigcap = true, bigoplus = true, bigotimes = true, bigvee = true, bigwedge = true,
              bigsqcup = true, lim = true, limsup = true, liminf = true, max = true, min = true, sup = true,
              inf = true }

-- Rewrites the commands above; everything else is left for the converter.
function M.expand(tex)
  if not tex:find("\\", 1, true) and not tex:find("{,}", 1, true) then return tex end
  local out, i = {}, 1
  while true do
    local at = tex:find("[\\{]", i)
    if not at then
      out[#out + 1] = tex:sub(i)
      return table.concat(out)
    end
    out[#out + 1] = tex:sub(i, at - 1)
    if tex:sub(at, at) == "{" then
      -- A decimal comma is tight in TeX. A command argument such as
      -- \mathrm{,} or \text{,} must keep its braces.
      if at > 1 and tex:sub(at - 1, at + 3):match("^%d{,}%d$") then
        out[#out + 1] = "\\text{,}"
        i = at + 3
      else
        out[#out + 1] = "{"
        i = at + 1
      end
    else
      local word = tex:match("^%a+", at + 1)
      if not word then
        out[#out + 1] = tex:sub(at, at + 1)
        i = at + 2
      else
        i = at + 1 + #word
        if TEXT[word] then
          out[#out + 1] = "\\" .. word
          while tex:match("^%s*{", i) do
            local _, stop = group(tex, tex:match("^%s*()", i))
            if not stop then break end
            out[#out + 1] = tex:sub(i, stop - 1)
            i = stop
            if not word:match("newcommand$") then break end
          end
        elseif ALIAS[word] then
          local value = ALIAS[word]
          -- An alias may name another command here (\argmax, \tg).
          out[#out + 1] = value:find("\\operatorname", 1, true) and M.expand(value) or value
          if value:match("%a$") and tex:match("^%a", i) then out[#out + 1] = " " end
        elseif COMMAND[word] then
          out[#out + 1], i = COMMAND[word](tex, i)
        else
          local how, stop = tex:match("^%s*\\(n?o?limits)()", i)
          if how and BIG[word] and not tex:match("^%a", stop) then
            out[#out + 1] = slot((how == "limits" and "limits(" or "scripts(") .. typst("\\" .. word) .. ")")
            i = stop
          elseif how == "limits" or how == "nolimits" then
            out[#out + 1] = "\\" .. word
            i = stop
          else
            out[#out + 1] = "\\" .. word
          end
        end
      end
    end
  end
end

-- ---------------------------------------------------------------------------
-- Multi-line math
-- ---------------------------------------------------------------------------
-- Split the TeX formula on \begin{...}...\end{...} environments, convert each
-- environment to Typst (recursing into cells and nested environments) and
-- hand the rest to the TeX -> Typst converter. Anything that cannot be
-- handled returns nil and the formula is shown as its source.

local CASES = { cases = "", dcases = "", rcases = "reverse: #true, ", drcases = "reverse: #true, " }
local MATRIX = {
  matrix = "none", smallmatrix = "none", pmatrix = '"("', bmatrix = '"["',
  Bmatrix = '"{"', vmatrix = '"|"', Vmatrix = '"‖"', subarray = "none",
}
for _, name in ipairs({ "matrix", "pmatrix", "bmatrix", "Bmatrix", "vmatrix", "Vmatrix" }) do
  MATRIX[name .. "*"] = MATRIX[name]
end
local ALIGNED = {
  aligned = true, align = true, ["align*"] = true, split = true,
  gathered = true, gather = true, ["gather*"] = true, eqnarray = true,
  ["eqnarray*"] = true, alignedat = true, ["alignat"] = true, ["alignat*"] = true,
}
local ARRAY = { array = true, darray = true }
local LEFT_DELIM = {
  ["("] = '"("', ["["] = '"["', ["\\{"] = '"{"', ["|"] = '"|"',
  ["\\|"] = '"‖"', ["."] = "none",
}

-- True when the TeX has rows aligned on & (which cannot go inside a call).
function M.has_rows(tex)
  for name in tex:gmatch("\\begin%s*{([%a*]+)}") do
    if ALIGNED[name] or name:match("^multline") or name:match("^equation") then return true end
  end
  return false
end

-- Environments can sit inside cells, hence the depth count; returns
-- (name, body, start, end).
local function find_env(tex, init)
  local pos = init
  while true do
    local s, e, name = tex:find("\\begin%s*{([%a*]+)}", pos)
    if not s then
      return nil
    end
    if CASES[name] or MATRIX[name] or ALIGNED[name] or ARRAY[name] then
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

-- Expanded TeX -> Typst, or nil. `top` is true for the formula itself: only
-- there can rows be aligned with Typst's own & and line breaks.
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
  inner = inner:gsub('%s*upright%(\\,%)%s*', '","')
  -- \frac{}{x}: an empty argument is an error in Typst.
  if inner:find("%(,") or inner:find(",%s*%)") then
    for _, name in ipairs({ "frac", "binom" }) do
      inner = inner:gsub("(%f[%a]" .. name .. ")(%b())", function(call, args)
        return call .. args:gsub("^%(%s*,", '("",'):gsub(",%s*%)$", ', "")')
      end)
    end
  end
  return inner
end

-- True when the text ends inside an open {...} or \left...\right.
local function is_open(tex)
  local depth = 0
  for c, word in tex:gmatch("([\\{}])(%a*)") do
    if c == "{" or (c == "\\" and word == "left") then
      depth = depth + 1
    elseif c == "}" or (c == "\\" and word == "right") then
      depth = depth - 1
    end
  end
  return depth > 0
end

-- Rows of a display environment keep display-size fractions and sums.
local function display_cells(rows)
  for _, cells in ipairs(rows) do
    for i, cell in ipairs(cells) do
      if cell:find("frac(", 1, true) or cell:find(" / ", 1, true) or cell:find("sum", 1, true) or cell:find("integral", 1, true)
        or cell:find("product", 1, true) or cell:find("lim", 1, true) then
        cells[i] = "display(" .. cell .. ")"
      end
    end
  end
end

-- The converted cells of each row, and the rows that have a rule above them.
local function rows_of(body)
  local rows = split_top(body, "\\\\")
  -- drop the empty last row left by a trailing \\
  while #rows > 0 and rows[#rows]:match("^%s*$") do
    table.remove(rows)
  end
  local out, rules = {}, {}
  for index, r in ipairs(rows) do
    while true do
      local rule = r:match("^%s*\\hline%f[%A]()") or r:match("^%s*\\hdashline%f[%A]()")
        or r:match("^%s*\\cline%s*{[^}]*}()")
      if not rule then break end
      if #out > 0 and rules[#rules] ~= #out then table.insert(rules, #out) end
      r = r:sub(rule)
    end
    if index == #rows and r:match("^%s*$") then break end -- a rule closing the table
    local cells = {}
    for _, c in ipairs(split_top(r, "&")) do
      local t = convert(c)
      if t == nil then return nil end
      table.insert(cells, t == "" and '""' or t)
    end
    table.insert(out, cells)
  end
  if rules[#rules] == #out then table.remove(rules) end
  return out, rules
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
function convert(tex, top)
  local name, body, s, e = find_env(tex, 1)
  if not name then
    return fragment(tex)
  end
  local before, after = tex:sub(1, s - 1), tex:sub(e + 1)
  local result

  local in_delimiters = ARRAY[name] and before:find("\\left%s*\\?[%(%[%.|{]%s*$")
  if is_open(before) and not (in_delimiters and not is_open(before:sub(1, in_delimiters - 1))) then
    local inner = convert(tex:sub(s, e))
    return inner and convert(before .. slot(inner) .. after, top)
  end

  if ARRAY[name] then
    local spec
    name = "array"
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
        result = { delim = d, align = spec:match("[lcr]"), spec = spec }
      end
    else
      result = { delim = "none", align = spec:match("[lcr]"), spec = spec }
    end
    if name == "array" then
      name = "__mat"
    end
  end

  if name:match("%*$") and MATRIX[name] then
    local align = body:match("^%s*%[([lcr])%]")
    if align then
      body = body:gsub("^%s*%[[lcr]%]", "", 1)
      result = { delim = MATRIX[name], align = align }
      name = "__mat"
    end
  elseif name == "subarray" then
    body = body:gsub("^%s*{[lcr]}", "", 1)
  end
  if name:match("^aligne?d?at%*?$") then
    -- {n} is the column-pair count, not content.
    body = body:gsub("^%s*{%s*%d+%s*}", "", 1)
  end
  local rows, rules = rows_of(body)
  if not rows then return nil end
  local code
  if name == "dcases" or name == "drcases" then display_cells(rows) end
  if CASES[name] then
    local args = {}
    for _, cells in ipairs(rows) do
      table.insert(args, table.concat(cells, " quad "))
    end
    code = "cases(" .. CASES[name] .. table.concat(args, ", ") .. ")"
    flags.grid = true
  elseif MATRIX[name] or name == "__mat" then
    local delim = MATRIX[name] or result.delim
    local al = ""
    if name == "__mat" and result.align and result.align ~= "c" then
      al = ", align: #" .. (result.align == "l" and "left" or "right")
    end
    local d = delim == "none" and "#none" or delim
    local lines = {}
    if #rules > 0 then
      table.insert(lines, "hline: (" .. table.concat(rules, ", ") .. ",)")
    end
    local columns, at = {}, 0
    local width = #(rows[1] or {})
    for c in (result and result.spec or ""):gsub("@{[^}]*}", ""):gmatch("[lcr|]") do
      if c ~= "|" then
        at = at + 1
      elseif at > 0 and at < width and columns[#columns] ~= at then
        table.insert(columns, at) -- outer rules have no Typst equivalent
      end
    end
    if #columns > 0 then
      table.insert(lines, "vline: (" .. table.concat(columns, ", ") .. ",)")
    end
    if #lines > 0 then
      al = al .. ", augment: #(" .. table.concat(lines, ", ") .. ", stroke: 0.5pt)"
    end
    code = "mat(delim: " .. d .. al .. ", " .. join_rows(rows, ", ", "; ") .. ")"
    flags.grid = true
  elseif top and not before:match("%S") and not after:match("[^%s,;%.]") then
    code = join_rows(rows, " & ", " \\ ")
    if #rows > 1 then flags.aligned = true end
  elseif #rows == 1 then
    code = table.concat(rows[1], " ")
  else
    if display then display_cells(rows) end
    code = "mat(delim: #none, row-gap: #0.6em, " .. join_rows(rows, " & ", "; ") .. ")"
    flags.grid = true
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

function M.convert(tex, top)
  local code = convert(M.expand(tex), top)
  return code and fill(code)
end

-- ---------------------------------------------------------------------------

-- \\tag{1}, taken out of the formula: the code of its text and the formula left.
local function take_tag(tex)
  local at, open = tex:match("()\\tag%*?%s*(){")
  if not at then return nil, tex end
  if M.has_rows(tex) then
    -- Typst numbers a block as a whole: keep a row's tag at the end of the row.
    return nil, (tex:gsub("\\tag(%*?)%s*(%b{})", function(star, text)
      return "\\qquad\\text{" .. (star == "" and "(" .. text:sub(2, -2) .. ")" or text:sub(2, -2)) .. "}"
    end))
  end
  local text, stop = group(tex, open)
  if not text then return nil, tex end
  if not tex:match("^\\tag%*", at) then text = "(" .. text .. ")" end
  return text, tex:sub(1, at - 1) .. tex:sub(stop)
end

-- About how many characters the longest row of a formula prints.
local function printed_length(typ)
  if #typ <= 50 then return #typ end
  local plain = typ:gsub('"([^"]*)"', function(text) return ("0"):rep(utf8.len(text) or #text) end)
    :gsub("#box%b()", "0000"):gsub("size: #%b()", ""):gsub("[%a%.]+%(", ""):gsub("%a[%a%.]+", "x")
    :gsub("[%s_^(){},]", "")
  local longest = 0
  for row in plain:gmatch("[^\\]+") do
    longest = math.max(longest, utf8.len(row) or #row)
  end
  return longest
end

-- A formula as Typst markup, or nil when it cannot be converted.
function M.formula(tex, is_display)
  slots, display = {}, is_display
  flags = { grid = false, aligned = false }
  local ok, code = pcall(function()
    local text = tex
    local tag
    if text:find("\\tag", 1, true) then tag, text = take_tag(text) end
    if display then text = text:gsub("^%s*\\displaystyle%f[%A]", "") end
    local typ = M.convert(text, true)
    if not typ then return nil end
    -- Rows aligned on & cannot sit in a line of text: use display math.
    if display or flags.aligned then
      local equation = "$ " .. typ .. " $"
      if tag then
        return "#{ set math.equation(numbering: _ => [$" .. (M.convert("\\text{" .. tag .. "}") or "") .. "$]); "
          .. equation .. " }"
      end
      if printed_length(typ) > 50 then
        -- Possibly wider than the page, where Typst would run off it.
        return "#layout(size => { let it = " .. equation .. "; let w = measure(it).width; "
          .. "if w > size.width { align(center, scale(size.width / w * 100%, reflow: true, box(width: w, it))) } else { it } })"
      end
      return equation
    end
    -- Systems and matrices at display size so fractions and scripts inside
    -- are not squeezed.
    if flags.grid then return "$display(" .. typ .. ")$" end
    return "$" .. typ .. "$"
  end)
  return ok and code or nil
end

return M
