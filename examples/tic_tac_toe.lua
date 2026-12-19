-- Крестики-нолики: неоновое поле рисуется прямо поверх игры (без ImGui-окна).
-- F9 — открыть/закрыть, ЛКМ — ход/кнопки.
script_name("Крестики-нолики")
script_author("0xcds4r")
script_version("1.1")
script_description("Неоновые крестики-нолики поверх игры (F9)")

local VK_F9 = 0x78

local WINS = {
    { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 },
    { 1, 4, 7 }, { 2, 5, 8 }, { 3, 6, 9 },
    { 1, 5, 9 }, { 3, 5, 7 },
}

local COL = {
    pink   = { 1.00, 0.36, 0.62 },
    cyan   = { 0.30, 0.92, 0.86 },
    purple = { 0.72, 0.52, 1.00 },
    gold   = { 1.00, 0.78, 0.35 },
    green  = { 0.45, 1.00, 0.72 },
    dim    = { 0.60, 0.64, 0.78 },
    white  = { 0.96, 0.97, 1.00 },
    dark   = { 0.05, 0.03, 0.10 },
    red    = { 1.00, 0.35, 0.42 },
}

local ui = {
    open = false,
    vsAI = true,
}

local game = {
    cells = { "", "", "", "", "", "", "", "", "" },
    turn = "X",
    over = false,
    result = nil,
    winLine = nil,
    scores = { X = 0, O = 0, draw = 0 },
}

local function resetBoard()
    game.cells = { "", "", "", "", "", "", "", "", "" }
    game.turn = "X"
    game.over = false
    game.result = nil
    game.winLine = nil
end

local function checkWinner(cells)
    for _, line in ipairs(WINS) do
        local a, b, c = cells[line[1]], cells[line[2]], cells[line[3]]
        if a ~= "" and a == b and b == c then
            return a, line
        end
    end
    for i = 1, 9 do
        if cells[i] == "" then return nil end
    end
    return "draw"
end

local function applyResult(result, line)
    if result then
        game.over = true
        game.result = result
        game.winLine = line
        game.scores[result] = (game.scores[result] or 0) + 1
    end
end

local function place(index, mark)
    if game.over or game.cells[index] ~= "" then return end
    if game.turn ~= mark then return end
    game.cells[index] = mark
    local result, line = checkWinner(game.cells)
    if result then
        applyResult(result, line)
        return
    end
    game.turn = (mark == "X") and "O" or "X"
end

local function minimax(cells, player)
    local result = checkWinner(cells)
    if result == "O" then return { score = 1 } end
    if result == "X" then return { score = -1 } end
    if result == "draw" then return { score = 0 } end
    local bestScore = (player == "O") and -2 or 2
    local bestMove = nil
    for i = 1, 9 do
        if cells[i] == "" then
            cells[i] = player
            local res = minimax(cells, (player == "O") and "X" or "O")
            cells[i] = ""
            if player == "O" then
                if res.score > bestScore then bestScore = res.score; bestMove = i end
            else
                if res.score < bestScore then bestScore = res.score; bestMove = i end
            end
        end
    end
    return { score = bestScore, move = bestMove }
end

local function aiMove()
    if game.over or game.turn ~= "O" then return end
    local copy = {}
    for i = 1, 9 do copy[i] = game.cells[i] end
    local res = minimax(copy, "O")
    local move = res.move
    if not move then
        for i = 1, 9 do
            if game.cells[i] == "" then move = i break end
        end
    end
    if move then place(move, "O") end
end

-- ---------------- Drawing ----------------

local function drawTextCentered(cx, cy, text, c, alpha, size)
    imgui.draw_text_centered(cx, cy, text, c[1], c[2], c[3], alpha or 1.0, size or 18.0)
end

local function drawButton(box, label, c, hovered, active)
    local bgAlpha = active and 0.30 or (hovered and 0.22 or 0.12)
    imgui.draw_rect_filled(box.x, box.y, box.w, box.h, c[1], c[2], c[3], bgAlpha, 6.0)
    imgui.draw_rect(box.x, box.y, box.w, box.h, c[1], c[2], c[3], active and 1.0 or 0.75, active and 2.0 or 1.5, 6.0)
    drawTextCentered(box.x + box.w * 0.5, box.y + box.h * 0.5, label, c, 1.0, 15.0)
end

local function pulse(c, low)
    local k = (math.sin(os.clock() * 4.0) + 1.0) * 0.5
    local m = (low or 0.65) + (1.0 - (low or 0.65)) * k
    return { c[1], c[2], c[3], m }
end

imgui.on_draw(function()
    if not ui.open then return end

    local io = imgui.get_io()
    local mx, my = io.mouse_pos[1], io.mouse_pos[2]
    local sw, sh = io.display_size[1], io.display_size[2]
    if not sw or sw < 100 then sw = 1280 end
    if not sh or sh < 100 then sh = 720 end

    local leftClicked = io.mouse_down.left and not ui.prevMouseDown
    ui.prevMouseDown = io.mouse_down.left

    local cell = math.floor(math.min(sw, sh) * 0.16)
    cell = math.max(84, math.min(128, cell))
    local boardSize = cell * 3
    local bx = math.floor((sw - boardSize) * 0.5)
    local by = math.floor((sh - boardSize) * 0.5) - 30

    -- Backdrop panel
    local pad = 26
    imgui.draw_rect_filled(bx - pad, by - pad - 82, boardSize + pad * 2, boardSize + pad * 2 + 176,
        COL.dark[1], COL.dark[2], COL.dark[3], 0.62, 14.0)
    imgui.draw_rect(bx - pad, by - pad - 82, boardSize + pad * 2, boardSize + pad * 2 + 176,
        COL.purple[1], COL.purple[2], COL.purple[3], 0.65, 1.5, 14.0)

    -- Header
    local cx = sw * 0.5
    drawTextCentered(cx, by - pad - 52, "VICE CITY TIC-TAC-TOE", COL.pink, 1.0, 26.0)
    drawTextCentered(cx, by - pad - 24, "NEON EDITION  ·  F9 — закрыть  ·  ЛКМ — ход", COL.cyan, 0.9, 13.0)

    -- Status + score
    local status, sc
    if game.over then
        if game.result == "draw" then status, sc = "НИЧЬЯ", pulse(COL.gold, 0.75)
        elseif game.result == "X" then status, sc = "ПОБЕДА: X", pulse(COL.green, 0.75)
        else status, sc = "ПОБЕДА: O", pulse(COL.pink, 0.75) end
    elseif ui.vsAI and game.turn == "O" then
        status, sc = "ХОД КОМПЬЮТЕРА (O)", pulse(COL.pink, 0.7)
    elseif ui.vsAI then
        status, sc = "ВАШ ХОД: X", pulse(COL.green, 0.7)
    else
        status, sc = (game.turn == "X") and "ХОД: X" or "ХОД: O",
            pulse((game.turn == "X") and COL.green or COL.pink, 0.7)
    end
    drawTextCentered(cx, by - 8, status, sc, sc[4], 18.0)

    local scoreY = by + boardSize + 20
    local parts = {
        { string.format("X  %d", game.scores.X or 0), COL.green },
        { "|", COL.dim },
        { string.format("O  %d", game.scores.O or 0), COL.pink },
        { "|", COL.dim },
        { string.format("НИЧЬИ  %d", game.scores.draw or 0), COL.gold },
    }
    local totalW, gap = 0, 18
    for _, p in ipairs(parts) do
        totalW = totalW + (#p[1]) * 11 + gap
    end
    local sx = cx - totalW * 0.5
    for _, p in ipairs(parts) do
        imgui.draw_text(sx, scoreY - 9, p[1], p[2][1], p[2][2], p[2][3], 1.0, 17.0)
        sx = sx + (#p[1]) * 11 + gap
    end

    -- Board cells
    local hoverIdx = nil
    for row = 0, 2 do
        for col = 0, 2 do
            local idx = row * 3 + col + 1
            local x = bx + col * cell
            local y = by + row * cell
            local hovered = mx >= x and mx < x + cell and my >= y and my < y + cell
            if hovered and not game.over and game.cells[idx] == "" and (not ui.vsAI or game.turn == "X") then
                hoverIdx = idx
            end
        end
    end

    -- Cell backgrounds / hover
    for row = 0, 2 do
        for col = 0, 2 do
            local idx = row * 3 + col + 1
            local x = bx + col * cell
            local y = by + row * cell
            if hoverIdx == idx then
                imgui.draw_rect_filled(x + 4, y + 4, cell - 8, cell - 8,
                    COL.cyan[1], COL.cyan[2], COL.cyan[3], 0.12, 8.0)
            elseif game.cells[idx] == "X" then
                imgui.draw_rect_filled(x + 4, y + 4, cell - 8, cell - 8,
                    COL.green[1], COL.green[2], COL.green[3], 0.05, 8.0)
            elseif game.cells[idx] == "O" then
                imgui.draw_rect_filled(x + 4, y + 4, cell - 8, cell - 8,
                    COL.pink[1], COL.pink[2], COL.pink[3], 0.05, 8.0)
            end
        end
    end

    -- Grid glow + lines
    for i = 1, 2 do
        local gx = bx + i * cell
        local gy = by + i * cell
        imgui.draw_line(gx, by, gx, by + boardSize, COL.cyan[1], COL.cyan[2], COL.cyan[3], 0.22, 8.0)
        imgui.draw_line(bx, gy, bx + boardSize, gy, COL.cyan[1], COL.cyan[2], COL.cyan[3], 0.22, 8.0)
        imgui.draw_line(gx, by, gx, by + boardSize, COL.cyan[1], COL.cyan[2], COL.cyan[3], 0.95, 2.5)
        imgui.draw_line(bx, gy, bx + boardSize, gy, COL.cyan[1], COL.cyan[2], COL.cyan[3], 0.95, 2.5)
    end
    imgui.draw_rect(bx, by, boardSize, boardSize, COL.cyan[1], COL.cyan[2], COL.cyan[3], 0.95, 3.0, 10.0)

    -- Marks
    for i = 1, 9 do
        local val = game.cells[i]
        if val ~= "" then
            local row = math.floor((i - 1) / 3)
            local col = (i - 1) % 3
            local cx2 = bx + col * cell + cell * 0.5
            local cy2 = by + row * cell + cell * 0.5
            local r = cell * 0.27
            if val == "X" then
                imgui.draw_line(cx2 - r, cy2 - r, cx2 + r, cy2 + r, COL.green[1], COL.green[2], COL.green[3], 0.25, 12.0)
                imgui.draw_line(cx2 + r, cy2 - r, cx2 - r, cy2 + r, COL.green[1], COL.green[2], COL.green[3], 0.25, 12.0)
                imgui.draw_line(cx2 - r, cy2 - r, cx2 + r, cy2 + r, COL.green[1], COL.green[2], COL.green[3], 1.0, 5.0)
                imgui.draw_line(cx2 + r, cy2 - r, cx2 - r, cy2 + r, COL.green[1], COL.green[2], COL.green[3], 1.0, 5.0)
            else
                imgui.draw_circle(cx2, cy2, r, COL.pink[1], COL.pink[2], COL.pink[3], 0.25, 12.0)
                imgui.draw_circle(cx2, cy2, r, COL.pink[1], COL.pink[2], COL.pink[3], 1.0, 5.0)
            end
        end
    end

    -- Winning line highlight
    if game.winLine then
        local a, b = game.winLine[1], game.winLine[3]
        local function centerPos(idx)
            local row = math.floor((idx - 1) / 3)
            local col = (idx - 1) % 3
            return bx + col * cell + cell * 0.5, by + row * cell + cell * 0.5
        end
        local x1, y1 = centerPos(a)
        local x2, y2 = centerPos(b)
        local ext = cell * 0.28
        local dx, dy = x2 - x1, y2 - y1
        local len = math.sqrt(dx * dx + dy * dy)
        if len > 0 then
            dx, dy = dx / len, dy / len
            x1, y1 = x1 - dx * ext, y1 - dy * ext
            x2, y2 = x2 + dx * ext, y2 + dy * ext
            imgui.draw_line(x1, y1, x2, y2, COL.gold[1], COL.gold[2], COL.gold[3], 0.35, 14.0)
            imgui.draw_line(x1, y1, x2, y2, COL.gold[1], COL.gold[2], COL.gold[3], 1.0, 4.0)
        end
    end

    -- Buttons under scoreboard
    local bw, bh = 170, 34
    local gapB = 12
    local totalBW = bw * 4 + gapB * 3
    local startX = cx - totalBW * 0.5
    local btnY = by + boardSize + 48
    local defs = {
        { label = "ПРОТИВ AI", active = ui.vsAI, color = COL.cyan, action = function()
            if not ui.vsAI then ui.vsAI = true; resetBoard() end
        end },
        { label = "2 ИГРОКА", active = not ui.vsAI, color = COL.cyan, action = function()
            if ui.vsAI then ui.vsAI = false; resetBoard() end
        end },
        { label = "НОВАЯ ПАРТИЯ", active = false, color = COL.green, action = resetBoard },
        { label = "СБРОС СЧЁТА", active = false, color = COL.gold, action = function()
            game.scores = { X = 0, O = 0, draw = 0 }
            resetBoard()
        end },
    }
    for i, def in ipairs(defs) do
        local box = { x = startX + (i - 1) * (bw + gapB), y = btnY, w = bw, h = bh }
        local hovered = mx >= box.x and mx < box.x + box.w and my >= box.y and my < box.y + box.h
        drawButton(box, def.label, def.color, hovered, def.active)
        if leftClicked and hovered then
            def.action()
        end
    end

    -- Board clicks
    if leftClicked and not game.over then
        for row = 0, 2 do
            for col = 0, 2 do
                local idx = row * 3 + col + 1
                local x = bx + col * cell
                local y = by + row * cell
                if mx >= x and mx < x + cell and my >= y and my < y + cell then
                    if not ui.vsAI or game.turn == "X" then
                        place(idx, game.turn)
                        if not game.over and ui.vsAI and game.turn == "O" then
                            aiMove()
                        end
                    end
                end
            end
        end
    end

    -- Footer hint
    drawTextCentered(cx, btnY + bh + 18, "X — крестики  ·  O — нолики", COL.dim, 0.8, 12.0)
end)

function main()
    print("Крестики-нолики загружены: F9 — открыть/закрыть")
    while true do
        wait(50)
        if isKeyPressed(VK_F9) then
            ui.open = not ui.open
            imgui.set_input_capture(ui.open)
            if ui.open then setCursorVisible(true) else setCursorVisible(false) end
        end
    end
end
