-- The order book: a form (docs/modding/experimental/controls.md), opened over the star chart with
-- the key W. The captain writes in it how many of each good they mean to have aboard.
--
-- The page's function describes all of the page from what is written, each time it is asked: as the
-- page opens and after everything the player does there. What is written is kept in the saved game
-- (starspeed.store, as `orders`). How the page looks is layouts/controls/order_book.json.
local ss = starspeed

local GOODS = {
  { id = "oil", name = "Lamp oil" },
  { id = "glass", name = "Glassware" },
  { id = "wire", name = "Copper wire" },
  { id = "tea", name = "Moss tea" },
  { id = "cloth", name = "Spun cloth" },
}

local SCHEMES = ss.control_schemes() -- the ready-made colour schemes, each { name =, label = }
local COLOURS = {}                   -- what the player reads for each
for i, scheme in ipairs(SCHEMES) do
  COLOURS[i] = scheme.label
end

local at = 1 -- the good chosen in the table

-- What is written of a good. (Read afresh each time: a game loaded since has another store.)
local function order_of(good)
  local orders = ss.store.orders or {}
  return orders[good.id] or { wanted = 0, note = "" }
end

local function write(good, key, value)
  local orders = ss.store.orders or {}
  local order = order_of(good)
  order[key] = value
  orders[good.id] = order
  ss.store.orders = orders
end

ss.page("order_book", function()
  local rows, short, any = {}, 0, false
  for i, good in ipairs(GOODS) do
    local aboard, order = ss.hold.count(good.id) or 0, order_of(good)
    rows[i] = { good.name, aboard, order.wanted > 0 and order.wanted or "-" }
    short = short + math.max(0, order.wanted - aboard)
    any = any or order.wanted > 0 or order.note ~= ""
  end
  local good = GOODS[at]
  local colours = ss.store.orders and ss.store.orders.scheme or 1

  return {
    kind = "form",
    layout = "order_book",
    scheme = SCHEMES[colours].name,
    items = {
      { row = {
        { words = "Order book" },
        { choice = "Colours", choices = COLOURS, value = colours, width = 240,
          tip = "The colours of this page.",
          change = function(which)
            local orders = ss.store.orders or {}
            orders.scheme = which
            ss.store.orders = orders
          end },
      } },
      { list = rows, lines = 5, value = at,
        columns = {
          { text = "Goods", share = 3 }, { text = "Aboard", share = 2 }, { text = "Wanted", share = 2 },
        },
        choose = function(row) at = row end },
      { panel = good.name, items = {
        { slider = "Wanted", min = 0, max = 20, value = order_of(good).wanted,
          tip = "How many you mean to have aboard.",
          change = function(count) write(good, "wanted", count) end },
        { text_field = "Note", letters = 24, value = order_of(good).note,
          change = function(text) write(good, "note", text) end },
      } },
      { row = {
        { words = short > 0 and ("Still to buy: %d"):format(short) or "Nothing left to buy." },
        { button = "Clear all", look = "danger", width = 100,
          enabled = any, why = "There is nothing to clear.",
          choose = function()
            for _, each in ipairs(GOODS) do
              ss.store.orders[each.id] = nil
            end
          end },
        { button = "Done", width = 100, choose = function() return "close" end },
      } },
    },
  }
end)

ss.register_action("mod.small-trade.order_book", { "key:w" }, "chart", "order_book")
