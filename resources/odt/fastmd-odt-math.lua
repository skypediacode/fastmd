-- FastMD ODT export filter, passed to the bundled document converter with
-- --lua-filter when the document has display math (see
-- ExportManager::exportViaConverter). Display math written inside a paragraph
-- (for example $$...$$ in the middle of a line, or indented in a list item)
-- would stay in that paragraph as a frame anchored to it. Give it a paragraph
-- of its own, centered like the blocks wrapOdtDisplayMath() wraps. It visits
-- every paragraph, which is why it is only used when it can matter.

local function isDisplayMath(el)
  return el.t == 'Math' and el.mathtype == 'DisplayMath'
end

local function isBreak(el)
  return el.t == 'Space' or el.t == 'SoftBreak' or el.t == 'LineBreak'
end

local function splitDisplayMath(el, make)
  local mathCount, hasText = 0, false
  for _, x in ipairs(el.content) do
    if isDisplayMath(x) then mathCount = mathCount + 1 elseif not isBreak(x) then hasText = true end
  end
  if mathCount == 0 or (mathCount == 1 and not hasText) then
    return nil
  end

  local blocks, run = pandoc.List(), pandoc.List()
  local function flush()
    while #run > 0 and isBreak(run[1]) do run:remove(1) end
    while #run > 0 and isBreak(run[#run]) do run:remove(#run) end
    if #run > 0 then blocks:insert(make(run)) end
    run = pandoc.List()
  end
  for _, x in ipairs(el.content) do
    if isDisplayMath(x) then
      flush()
      blocks:insert(pandoc.Div({ pandoc.Para({ x }) },
        pandoc.Attr('', {}, { ['custom-style'] = 'FastMDCenteredMath' })))
    else
      run:insert(x)
    end
  end
  flush()
  return blocks
end

function Para(el)
  return splitDisplayMath(el, pandoc.Para)
end

function Plain(el)
  return splitDisplayMath(el, pandoc.Plain)
end
