-- The order book: a page of controls (docs/modding/experimental/controls.md), opened over the star
-- chart with the key W. The captain writes in it how many of each good they mean to have aboard.
--
-- What is on the page is layouts/controls/order_book.json; this script fills its table, answers the
-- controls and keeps what is written in the saved game (starspeed.store, as `orders`).
local ss = starspeed

local GOODS = {
  { id = "oil", name = "Lamp oil" },
  { id = "glass", name = "Glassware" },
  { id = "wire", name = "Copper wire" },
  { id = "tea", name = "Moss tea" },
  { id = "cloth", name = "Spun cloth" },
}
-- The ready-made colour schemes, and what the page calls them.
local SCHEMES = { "midnight", "ember", "lagoon", "forest", "orchid", "slate",
                  "brass", "rose", "phosphor", "paper", "glacier", "contrast" }
local COLOURS = { "Midnight", "Ember", "Lagoon", "Forest", "Orchid", "Slate",
                  "Brass", "Rose", "Phosphor", "Paper", "Glacier", "High contrast" }

ss.controls("order_book", function(p)
  -- (Read each time the page opens: a game loaded since has another store.)
  local orders = ss.store.orders or {}
  ss.store.orders = orders
  local at = 1 -- the good chosen in the table

  local function kept(good)
    orders[good.id] = orders[good.id] or { wanted = 0, note = "" }
    return orders[good.id]
  end

  -- What follows from what is written: the table, the words at the foot and the Clear button.
  local function show()
    local rows, short, any = {}, 0, false
    for i, good in ipairs(GOODS) do
      local aboard, order = ss.hold.count(good.id) or 0, kept(good)
      rows[i] = { good.name, aboard, order.wanted > 0 and order.wanted or "-" }
      short = short + math.max(0, order.wanted - aboard)
      any = any or order.wanted > 0 or order.note ~= ""
    end
    p.fill("goods", rows)
    p.set("short", short > 0 and ("Still to buy: %d"):format(short) or "Nothing left to buy.")
    p.enable("clear", any, "There is nothing to clear.")
  end

  local function choose(row)
    at = row
    local order = kept(GOODS[at])
    p.set("chosen", GOODS[at].name)
    p.set("wanted", order.wanted)
    p.set("note", order.note)
  end

  local function colour(which)
    orders.scheme = which
    p.scheme(SCHEMES[which])
  end

  p.fill("colours", COLOURS)
  p.set("colours", orders.scheme or 1)
  colour(orders.scheme or 1)
  choose(1)
  show()

  p.on("colours", colour)
  p.on("goods", choose)
  p.on("wanted", function(count)
    kept(GOODS[at]).wanted = count
    show()
  end)
  p.on("note", function(text)
    kept(GOODS[at]).note = text
    show()
  end)
  p.on("clear", function()
    for _, good in ipairs(GOODS) do
      orders[good.id] = nil
    end
    choose(at)
    show()
  end)
  p.on("done", p.close)
end)

ss.register_action("mod.small-trade.order_book", { "key:w" }, "chart", "controls.order_book")
