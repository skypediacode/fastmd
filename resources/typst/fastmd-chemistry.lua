-- fastmd-chemistry.lua
-- mhchem notation (\ce{...}, \pu{...}) to native Typst math, for FastMD's
-- Professional PDF export. The preview and Standard PDF use KaTeX's mhchem;
-- this reads the same notation and follows its rules for what is a subscript,
-- a charge, a bond or a stoichiometric number.
--
-- Loaded by fastmd-math.lua only for documents that contain chemistry:
--   local chemistry = dofile("fastmd-chemistry.lua")(convert)
-- `convert` turns a TeX fragment into Typst math (or raises an error).
-- Both functions return one Typst math atom, safe inside any call or script.

return function(convert)

local ce

local function quote(s)
  return '"' .. s:gsub("\\", "\\\\"):gsub('"', '\\"') .. '"'
end

-- Typst prints a space next to text, so atoms that belong together are written
-- without one. After anything but a string or a closing bracket the space
-- stays: `thin(` would be a call.
local function join(parts)
  local out = {}
  for i, part in ipairs(parts) do
    if i > 1 and not (out[#out]:match('["%)%]]$') and part:match('^["%(%[%a]')
        and not part:match("^arrow") and not part:match("^harpoons") and not part:match("^med")
        and not part:match("^thin") and not part:match("^attach%(limits")) then
      out[#out + 1] = " "
    end
    out[#out + 1] = part
  end
  return table.concat(out)
end

-- The text between an opening bracket at `i` and its partner, and the index
-- after it. nil when it is never closed.
local PARTNER = { ["("] = ")", ["["] = "]", ["{"] = "}" }

local function enclosed(s, i)
  local open = s:sub(i, i)
  local close, depth, j = PARTNER[open], 0, i
  while j <= #s do
    local c = s:sub(j, j)
    if c == "\\" then
      j = j + 1
    elseif c == open then
      depth = depth + 1
    elseif c == close then
      depth = depth - 1
      if depth == 0 then
        return s:sub(i + 1, j - 1), j + 1
      end
    end
    j = j + 1
  end
  return nil
end

-- "\name" with the {...} groups right behind it, and the index after them.
local function command(s, i)
  local stop = i + 1 + #(s:match("^%a+", i + 1) or s:sub(i + 1, i + 1))
  while s:sub(stop, stop) == "{" do
    local _, after = enclosed(s, stop)
    if not after then break end
    stop = after
  end
  return s:sub(i, stop - 1), stop
end

local function dollar(s, i)
  local tex = s:match("^%$([^$]*)%$", i)
  if tex then
    return "italic(" .. convert(tex) .. ")", i + #tex + 2
  end
  return quote("$"), i + 1
end

-- A subscript or superscript written in braces: digits and signs as they are,
-- a letter standing alone is a variable, anything longer is upright text.
local function script(s)
  local out, i = {}, 1
  while i <= #s do
    local c = s:sub(i, i)
    if c:match("%s") then
      i = i + 1
    elseif c == "\\" then
      local tex, stop = command(s, i)
      out[#out + 1], i = convert(tex), stop
    elseif c == "$" then
      out[#out + 1], i = dollar(s, i)
    elseif c:match("%d") then
      local number = s:match("^%d+[%.,]?%d*", i)
      out[#out + 1], i = number:find("[%.,]") and quote(number) or number, i + #number
    elseif c:match("[%a\128-\255]") then
      local word = s:match("^[%a\128-\255]+", i)
      out[#out + 1] = word:match("^%l$") and "italic(" .. word .. ")" or quote(word)
      i = i + #word
    elseif c == "+" or c == "-" then
      out[#out + 1], i = c, i + 1
    elseif c == "." then
      out[#out + 1], i = "bullet", i + 1
    elseif c == "*" then
      out[#out + 1], i = "ast", i + 1
    else
      out[#out + 1], i = quote(c), i + 1
    end
  end
  return join(out)
end

local ARROWS = {
  { "<=>>", "right" }, { "<<=>", "left" }, { "<=>", "equal" }, { "<-->", "both" },
  { "<->", "arrow.l.r" }, { "->", "arrow.r" }, { "<-", "arrow.l" },
  { "→", "arrow.r" }, { "⟶", "arrow.r" }, { "⇌", "equal" }, { "↔", "arrow.l.r" },
}

-- Not every math font can stretch a harpoon (Cambria Math cannot), so a pair
-- that needs a length is drawn: `top` and `bottom` in em.
local function harpoons(top, bottom)
  local width = math.max(top, bottom)
  local function half(length, y, tip, barb)
    local x = (width - length) / 2
    local at = tip > 0 and x + length or x
    return string.format(
      "place(line(start: (%.2fem, %.2fem), end: (%.2fem, %.2fem), stroke: 0.045em)); "
      .. "place(line(start: (%.2fem, %.2fem), end: (%.2fem, %.2fem), stroke: 0.045em))",
      x, y, x + length, y, at - tip * 0.2, y + barb, at, y)
  end
  return string.format('class("relation", #box(width: %.2fem, height: 0.45em, {%s; %s}))',
                       width, half(top, 0.14, 1, -0.14), half(bottom, 0.3, -1, 0.14))
end

-- Rough width in em of a label set in script size: only what is printed counts.
local function label_width(label)
  local text = label:gsub("%f[%a]italic%f[%A]", ""):gsub('[%s"(){}_^]', "")
  return 0.42 * (utf8.len(text) or #text)
end

local function arrow(kind, above, below)
  local plain = above == "" and below == ""
  local base
  if kind == "equal" and plain then
    return "harpoons.rtlb"
  elseif kind == "both" then
    base = "arrows.rl"
  elseif kind == "equal" or kind == "left" or kind == "right" then
    local width = math.max(1.9, label_width(above) + 0.9, label_width(below) + 0.9)
    base = harpoons(kind == "left" and width * 0.6 or width, kind == "right" and width * 0.6 or width)
  elseif plain then
    return kind .. ".long"
  else
    base = "stretch(" .. kind .. ", size: #(100% + 1.2em))"
  end
  if plain then
    return base
  end
  return "attach(limits(" .. base .. ")" .. (above ~= "" and ", t: " .. above or "")
    .. (below ~= "" and ", b: " .. below or "") .. ")"
end

local BOND = {
  ["-"] = 'class("normal", -)', ["1"] = 'class("normal", -)',
  ["="] = 'class("normal", =)', ["2"] = 'class("normal", =)',
  ["#"] = 'class("normal", ≡)', ["3"] = 'class("normal", ≡)',
  ["~"] = 'class("normal", dots.h.c)', ["~-"] = 'class("normal", ≃)',
  ["~="] = 'class("normal", ≅)', ["~--"] = 'class("normal", ≅)', ["-~-"] = 'class("normal", ≅)',
  ["..."] = 'class("normal", dots.h.c)', ["...."] = 'class("normal", dots.h.c)',
  ["->"] = 'class("normal", arrow.r)', ["<-"] = 'class("normal", arrow.l)',
}

local SPACE = { [" "] = "med", [","] = "thin", [";"] = "thick", [":"] = "med", ["!"] = "", ["/"] = "" }

-- One run of mhchem notation as space-separated Typst math.
local function formula(s)
  local out = {}
  local cur       -- the atom being built: base, sub, sup, number
  local pre       -- scripts written before their atom (isotopes)
  local gap = true         -- nothing before this, or a space
  local after_bond = false -- the entity started with a bond: its last "-" is one too
  local i, n = 1, #s

  local function flush()
    if pre and not cur then
      cur = { base = '""' }
    end
    if cur then
      local text = cur.base
      if pre then
        text = "attach(" .. text .. (pre.sup and ", tl: " .. pre.sup or "")
          .. (pre.sub and ", bl: " .. pre.sub or "") .. ")"
      end
      if cur.sub then text = text .. "_(" .. cur.sub .. ")" end
      -- A charge stands after the subscript, not above it (as mhchem and IUPAC).
      if cur.sup then text = text .. (cur.sub and ' ""' or "") .. "^(" .. cur.sup .. ")" end
      out[#out + 1] = text
    end
    cur, pre = nil, nil
  end

  local function emit(code)
    flush()
    if code ~= "" then out[#out + 1] = code end
  end

  local function atom(base, number)
    if cur then
      local was_number = cur.number
      flush()
      if was_number and not number then out[#out + 1] = "thin" end
    end
    cur = { base = base, number = number }
    gap = false
  end

  local function add_script(which, code)
    local target = cur
    if not target then
      pre = pre or {}
      target = pre
    elseif target[which] and which == "sub" then
      flush()
      cur = { base = '""' }
      target = cur
    end
    target[which] = target[which] and target[which] .. " " .. code or code
    gap = false
  end

  while i <= n do
    local c = s:sub(i, i)
    local rest = s:sub(i)
    local following = s:sub(i + 1, i + 1)
    local ends = following == "" or following:match("%s") ~= nil

    if c:match("%s") then
      local was_text, was_number = cur ~= nil, cur and cur.number
      flush()
      i = i + #s:match("^%s+", i)
      local ahead = s:sub(i, i)
      -- Operators and arrows bring their own space.
      if was_text and i <= n and not s:match("^[%+%-=][%s]", i) and not s:match("^[<→⟶⇌↔]", i)
        and not s:match("^%->", i) and ahead ~= "," then
        out[#out + 1] = was_number and "thin" or "med"
      end
      gap, after_bond = true, false
      goto continue
    end

    for _, a in ipairs(ARROWS) do
      if rest:sub(1, #a[1]) == a[1] then
        i = i + #a[1]
        local labels = { "", "" }
        for k = 1, 2 do
          if s:sub(i, i) == "[" then
            local inner, stop = enclosed(s, i)
            if not inner then break end
            labels[k], i = inner:match("%S") and formula(inner) or "", stop
          end
        end
        emit(arrow(a[2], labels[1], labels[2]))
        gap, after_bond = true, false
        goto continue
      end
    end

    if gap and (c == "v" or c == "^") and ends then
      emit('class("normal", ' .. (c == "v" and "arrow.b" or "arrow.t") .. ")")
      i = i + 1
    elseif rest:match("^%([v%^]%)") then
      emit('class("normal", ' .. (following == "v" and "arrow.b" or "arrow.t") .. ")")
      i = i + 3
    elseif rest:match("^%+/?%-") then
      emit("plus.minus")
      i = i + (following == "/" and 3 or 2)
    elseif (c == "+" or c == "-" or c == "=") and gap and ends then
      emit(c)
      i = i + 1
    elseif c == "+" then
      if cur then add_script("sup", "+") else emit("+") end
      i = i + 1
    elseif c == "-" then
      local last = following == "" or following:match("[%s,;%)%]}/_]") or rest:match("^%-%(%l+%)")
      if cur and last and not after_bond then
        add_script("sup", "-")
      elseif gap and following:match("%d") then
        emit('class("unary", -)')
      else
        if gap then after_bond = true end
        emit(BOND["-"])
        gap = false
      end
      i = i + 1
    elseif c == "=" or c == "#" then
      emit(BOND[c])
      gap = false
      i = i + 1
    elseif c == "~" then
      local bond = rest:match("^~%-%-") or rest:match("^~[%-=]") or "~"
      emit(BOND[bond])
      gap = false
      i = i + #bond
    elseif c == "^" or c == "_" then
      local which = c == "^" and "sup" or "sub"
      i = i + 1
      local inner, stop
      if following == "{" then
        inner, stop = enclosed(s, i)
      elseif following == "(" and which == "sup" then
        inner, stop = enclosed(s, i)
        if inner and not inner:match("^%-?%d+$") then inner = nil end
      end
      local code
      if inner then
        code, i = script(inner), stop
      elseif following == "\\" then
        local tex
        tex, i = command(s, i)
        code = convert(tex)
      elseif following == "$" then
        code, i = dollar(s, i)
      else
        local text = s:match("^%d+", i) or s:match("^[\192-\255][\128-\191]*", i) or s:sub(i, i)
        code, i = script(text), i + #text
      end
      if code ~= "" then add_script(which, code) end
    elseif c:match("%d") or rest:match("^%.%d") then
      if cur and not cur.number and c ~= "." then
        local digits = s:match("^%d+", i)
        add_script("sub", digits)
        i = i + #digits
      elseif cur then
        emit('class("normal", dot.c)') -- CuSO4.5H2O
        i, gap = i + 1, true
      else
        local top, bottom = rest:match("^(%d+)/(%d+)")
        if top then
          atom("frac(" .. top .. ", " .. bottom .. ")", true)
          i = i + #top + #bottom + 1
        else
          local number = rest:match("^%d+[%.,]%d+") or rest:match("^%.?%d+")
          atom(number:find("[%.,]") and quote(number) or number, true)
          i = i + #number
        end
      end
    elseif not cur and rest:match("^%(%d+/%d+%)") then
      local top, bottom = rest:match("^%((%d+)/(%d+)%)")
      atom("(frac(" .. top .. ", " .. bottom .. "))", true)
      i = i + #top + #bottom + 3
    elseif c == "(" and (rest:match("^%(%l%l?%l?%)[%s,%)%]]") or rest:match("^%(%l%l?%l?%)$")) then
      local state = rest:match("^%(%l+%)") -- (aq), (s), (l), (g)
      atom(quote(state))
      i = i + #state
    elseif c == "(" or c == "[" or c == "{" then
      local inner, stop = enclosed(s, i)
      if inner then
        local bond = after_bond
        local code = formula(inner)
        if c == "{" then
          if code ~= "" then atom(code:find(" ", 1, true) and "upright(" .. code .. ")" or code) end
        else
          atom(c .. code .. PARTNER[c])
        end
        after_bond = bond
        i = stop
      else
        atom(quote(c))
        i = i + 1
      end
    elseif (cur == nil or cur.number) and c:match("%l") and rest:match("^%l%s*%u") then
      local was_number = cur ~= nil
      flush() -- nH2O, 2nH2O, x Na...: a variable amount
      if was_number then out[#out + 1] = "thin" end
      cur = { base = "italic(" .. c .. ")", number = true }
      gap = false
      i = i + 1
    elseif c:match("%a") or (c:byte() >= 128 and not rest:match("^·") and not rest:match("^⋅")) then
      local word = c:byte() < 128 and s:match("^%a+", i) or s:match("^[\128-\255]+", i)
      while true do -- letters of any script, stopping at symbols handled above
        local more = s:match("^%a+", i + #word) or s:match("^[\195\196\197\198\225][\128-\191]+", i + #word)
        if not more then break end
        word = word .. more
      end
      atom(quote(word))
      i = i + #word
    elseif c == "." or c == "*" or rest:match("^·") or rest:match("^⋅") then
      local dots = rest:match("^%.%.%.+")
      emit(dots and "dots.h" or 'class("normal", dot.c)')
      i, gap = i + #(dots or rest:match("^·") or rest:match("^⋅") or c), true
    elseif c == "$" then
      local code
      code, i = dollar(s, i)
      atom(code)
    elseif c == "\\" then
      if SPACE[following] then
        emit(SPACE[following])
        i, gap = i + 2, true
      elseif following == "\\" or following == "" then
        i = i + 2
      else
        local tex, stop = command(s, i)
        local name, inner = tex:match("^\\(%a+){(.*)}$")
        if name == "bond" then
          emit(BOND[inner] or BOND["-"])
          gap = false
        elseif name == "ce" then
          atom(ce(inner))
        elseif tex:match("^\\[a-z]*arrow$") then
          emit(convert(tex))
        else
          atom(convert(tex))
        end
        i = stop
        if tex:match("%a$") then i = i + #(s:match("^%s*", i)) end -- the space ends the name
      end
    elseif c == "," or c == ";" then
      emit(quote(c))
      if ends then out[#out + 1] = "med" end
      i, gap = i + 1, true
      i = i + #(s:match("^%s*", i))
    else
      atom(quote(c))
      i = i + 1
    end
    ::continue::
  end
  flush()
  return join(out)
end

function ce(s)
  local code = formula(s)
  return code == "" and '""' or "upright(" .. code .. ")"
end

-- \pu{1.2e3 kJ mol^-1}: a number with an optional exponent, then units.
local function pu(s, units_only)
  local out, i = {}, 1
  s = s:match("^%s*(.-)%s*$")
  local number = not units_only and (s:match("^[%+%-]?%d+[%.,]?%d*") or s:match("^[%+%-]?%.%d+"))
  if number then
    i = #number + 1
    out[1] = (number:sub(1, 1) == "-" and 'class("unary", -) ' or number:sub(1, 1) == "+" and 'class("unary", +) ' or "")
      .. quote((number:gsub("^[%+%-]", "")))
    local exponent = s:match("^[eE]([%+%-]?%d+)", i)
    if exponent then
      out[#out + 1] = "times 10^(" .. exponent:gsub("^%+", "") .. ")"
      i = i + 1 + #exponent
    end
  end
  local above, below = s:sub(i):match("^%s*([^/]+)//([^/]+)$") -- kJ//mol: a fraction
  if above then
    out[#out + 1] = (number and "thin " or "") .. "frac(" .. pu(above, true) .. ", " .. pu(below, true) .. ")"
    i = #s + 1
  end
  while i <= #s do
    local c = s:sub(i, i)
    if c:match("%s") then
      i = i + #s:match("^%s+", i)
      out[#out + 1] = "thin"
    elseif c == "^" then
      local inner, stop
      if s:sub(i + 1, i + 1) == "{" then inner, stop = enclosed(s, i + 1) end
      if not inner then
        inner = s:match("^[%+%-]?%d+", i + 1) or s:sub(i + 1, i + 1)
        stop = i + 1 + #inner
      end
      out[math.max(#out, 1)] = (out[#out] or '""') .. "^(" .. script(inner) .. ")"
      i = stop
    elseif s:match("^%a+[%+%-]?%d+", i) then
      local unit, power = s:match("^(%a+)([%+%-]?%d+)", i) -- m2, mol-1
      out[#out + 1] = quote(unit) .. "^(" .. power .. ")"
      i = i + #unit + #power
    elseif c:match("[%a\128-\255%%]") then
      local unit = s:match("^[%a\128-\255%%]+", i)
      out[#out + 1] = quote(unit)
      i = i + #unit
    elseif c == "\\" then
      local tex, stop = command(s, i)
      out[#out + 1] = SPACE[tex:sub(2)] or convert(tex)
      i = stop
      if tex:match("%a$") then i = i + #(s:match("^%s*", i)) end
    elseif c == "*" or c == "." then
      out[#out + 1] = "dot.c"
      i = i + 1
    elseif c == "$" then
      out[#out + 1], i = dollar(s, i)
    else
      local text = s:match("^%d+[%.,]?%d*", i) or c
      out[#out + 1] = quote(text)
      i = i + #text
    end
  end
  return #out == 0 and '""' or "upright(" .. join(out) .. ")"
end

return { ce = ce, pu = pu }

end
