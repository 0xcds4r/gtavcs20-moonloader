-- Example: handle voice transcripts delivered by an STT helper via POST /api/voice.
script_name("Voice Commands Example")
script_author("AI Bridge")
script_version("1.0")

local function hasAny(text, words)
    for _, word in ipairs(words) do
        if text:find(word, 1, true) then return true end
    end
    return false
end

function onVoiceCommand(text)
    print("voice command: " .. tostring(text))
    local lower = string.lower(tostring(text))

    if hasAny(lower, { "heal", "health", "лечи", "здоров" }) then
        setPlayerHealth(100)
        print("voice: player healed")
    end
    if hasAny(lower, { "money", "cash", "деньг", "денег" }) then
        addPlayerMoney(1000)
        print("voice: +$1000")
    end
    if hasAny(lower, { "spawn car", "car", "машин", "тачк" }) then
        local x, y, z = getPlayerPos()
        if x then
            request_model(172)
            for _ = 1, 30 do
                wait(100)
                if has_model_loaded(172) then break end
            end
            local car = create_car(172, x + 4.0, y + 3.0, z)
            if car and car ~= 0 then
                set_car_heading(car, 0.0)
                add_blip_for_car(car)
                print("voice: spawned Cheetah " .. tostring(car))
            end
        end
    end
end

function main()
    wait(-1)
end
