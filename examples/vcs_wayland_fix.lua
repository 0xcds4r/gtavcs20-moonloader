-- Script-level workaround for GTA VCS 20th Anniversary crashes when Wine/Wayland
-- changes the window scale/resolution and ChangeDisplaySettings fails
-- (DISP_CHANGE_BADMODE), which leaves null renderer resources behind.
--
-- After the game world has loaded, this script:
--   * redirects the window-size-change branch (RVA 0x9654C7: jne -> jmp) so the
--     game ignores resolution changes and keeps its working render size;
--   * NOPs two post-device-reset reinit calls (RVAs 0x9656B6, 0x96575D) that can
--     dereference a null factory pointer after a failed device reset.
-- Original bytes are verified before patching.
script_name("VCS Wayland Scale Fix")
script_author("0xcds4r")
script_version("0.3")
script_description("Prevents Wine/Wayland window-scale crashes by ignoring resolution changes")

local PATCHES = {
    -- 0x9654C7: jne +0x50 -> jmp +0x50 (skip the whole resize/reinit block)
    { rva = 0x9654C7, expected = "\x75\x50", replacement = "\xEB\x50", name = "skip-resize-branch" },
    -- 0x9656B6 and 0x96575D: calls to the reinit routine 0x96A0E0 -> NOP
    { rva = 0x9656B6, expected = "\xE8\x25\x4A\x00\x00", replacement = string.rep("\x90", 5), name = "nop-reset-reinit-1" },
    { rva = 0x96575D, expected = "\xE8\x7E\x49\x00\x00", replacement = string.rep("\x90", 5), name = "nop-reset-reinit-2" },
}

local function applyPatch()
    local base = memory.base()
    if not base then
        print("VCS Wayland fix: game base not found")
        return false
    end
    local patched, already, mismatched = 0, 0, 0
    for _, p in ipairs(PATCHES) do
        local addr = base + p.rva
        local cur = memory.readBytes(addr, #p.expected)
        if cur == p.expected then
            if memory.writeBytes(addr, p.replacement, true) then
                patched = patched + 1
                print(string.format("VCS Wayland fix: %s patched at 0x%X", p.name, addr))
            else
                print(string.format("VCS Wayland fix: %s write failed at 0x%X", p.name, addr))
            end
        elseif cur == p.replacement then
            already = already + 1
        else
            mismatched = mismatched + 1
            print(string.format("VCS Wayland fix: %s unexpected bytes at 0x%X (%s)", p.name, addr, tostring(cur)))
        end
    end
    print(string.format("VCS Wayland fix: patched=%d already=%d mismatched=%d", patched, already, mismatched))
    return patched > 0 or already > 0
end

function main()
    -- Wait for the world so initial window/device setup is already complete.
    while not isPlayerPlaying() do
        wait(250)
    end
    wait(1500)
    applyPatch()
    while true do
        wait(1000)
    end
end
