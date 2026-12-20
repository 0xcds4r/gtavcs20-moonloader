script_name("Perf Bench")
script_author("0xcds4r")
script_description("Measures Tick, gameplay poll and SCM call timings")

local function dump(label, stats)
    print(string.format("PERF %s tickCount=%d tickAvgMs=%.3f tickMaxMs=%.3f gameplayPollCount=%d gameplayPollAvgMs=%.3f gameplayPollMaxMs=%.3f scmInvokeCount=%d scmInvokeAvgMs=%.3f scmInvokeMaxMs=%.3f trackedPeds=%d trackedVehicles=%d",
        label,
        stats.tickCount or 0, stats.tickAvgMs or 0, stats.tickMaxMs or 0,
        stats.gameplayPollCount or 0, stats.gameplayPollAvgMs or 0, stats.gameplayPollMaxMs or 0,
        stats.scmInvokeCount or 0, stats.scmInvokeAvgMs or 0, stats.scmInvokeMaxMs or 0,
        stats.trackedPeds or 0, stats.trackedVehicles or 0))
end

function main()
    local waited = 0
    while not (isPlayerPlaying() and game.isGameLoaded() and getPlayerChar()) and waited < 15000 do
        wait(100)
        waited = waited + 100
    end
    wait(1000)

    game.resetPerformanceStats()
    wait(5000)
    dump("idle", game.getPerformanceStats())

    local peds = {}
    for _, h in ipairs(game.getPeds(5)) do peds[#peds + 1] = h end
    local vehicles = {}
    for _, h in ipairs(game.getVehicles(10)) do vehicles[#vehicles + 1] = h end
    for _, h in ipairs(peds) do trackPed(h) end
    for _, h in ipairs(vehicles) do trackVehicle(h) end
    wait(200)

    game.resetPerformanceStats()
    wait(5000)
    dump("tracked", game.getPerformanceStats())

    for _, h in ipairs(peds) do untrackPed(h) end
    for _, h in ipairs(vehicles) do untrackVehicle(h) end
    print("PERF_BENCH_DONE")
end
