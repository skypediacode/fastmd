-- fastmd-large.lua
-- The same filters for documents too large for the converter's normal route.
-- It refuses a changed document of more than 1.5 million nodes (about 5 MB of
-- text), but not one that a filter only reads. So this filter reads: each
-- top-level block is filtered and written to Typst on its own, into
-- <output file>.parts, and the document itself is left alone. FastMD uses that
-- file instead of the converter's output.

local dir = pandoc.path.directory(PANDOC_SCRIPT_FILE)
local function load(name) return dofile(pandoc.path.join({ dir, name })) end
-- Both filters keep their place in the document, and the HTML one runs twice:
-- before the survey for the Typst filter, and before that filter itself.
local html, html_again = load("fastmd-html.lua"), load("fastmd-html.lua")
local survey, inline_html, main = table.unpack(load("fastmd-typst.lua"))

local out = assert(io.open(PANDOC_STATE.output_file .. ".parts", "wb"))

local function each_block(handle)
  return {
    traverse = "topdown",
    Block = function(block)
      handle(pandoc.Blocks({ block }))
      return nil, false
    end,
  }
end

return {
  html[1],
  html_again[1],
  each_block(function(blocks) blocks:walk(html[2]):walk(survey) end),
  each_block(function(blocks)
    blocks = blocks:walk(html_again[2]):walk(inline_html):walk(main)
    if #blocks > 0 then
      out:write(pandoc.write(pandoc.Pandoc(blocks), "typst", { wrap_text = "none" }), "\n\n")
    end
  end),
  { traverse = "topdown", Pandoc = function() out:close() end },
}
