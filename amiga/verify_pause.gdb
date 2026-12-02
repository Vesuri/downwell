set pagination off
set confirm off
target remote 127.0.0.1:2345
break downwellPauseVerifyReady
continue
set $field = 313.0 * 256.0
printf "Pause screens: %lu composed both ways, %lu differing\n", gDownwellPauseVerifyScreens, gDownwellPauseVerifyFailures
printf "Plain composition (W1.10): mean %.1f ms, worst %.1f ms\n", 20.0 * gDownwellPauseVerifyPlainTicks / $field / gDownwellPauseVerifyScreens, 20.0 * gDownwellPauseVerifyPlainMax / $field
printf "W1.40 composition and publish: mean %.1f ms, worst %.1f ms (publish worst %.2f ms)\n", 20.0 * gDownwellPauseVerifyFastTicks / $field / gDownwellPauseVerifyScreens, 20.0 * gDownwellPauseVerifyFastMax / $field, 20.0 * gDownwellPauseVerifyPublishMax / $field
printf "First difference: screen %lu byte %lu (plane %lu row %lu byte %lu) plain/fast/shown %06lx\n", gDownwellPauseVerifyDiffScreen, gDownwellPauseVerifyFirstDiff, gDownwellPauseVerifyFirstDiff / 13632, gDownwellPauseVerifyFirstDiff % 13632 / 48, gDownwellPauseVerifyFirstDiff % 48, gDownwellPauseVerifyDiffValues
set $i = 0
while $i < gDownwellPauseVerifyScreens && $i < 80
    printf "%.1f ", 20.0 * gDownwellPauseVerifyScreenTicks[$i] / $field
    set $i = $i + 1
end
printf "\n"
if gDownwellPauseVerifyPlain != 0
    dump binary memory .run/pause-plain.bin gDownwellPauseVerifyPlain gDownwellPauseVerifyPlain+27264
    dump binary memory .run/pause-fast.bin gDownwellPauseVerifyFast gDownwellPauseVerifyFast+27264
end
if gDownwellPauseVerifyFailures != 0 || gDownwellPauseVerifyScreens < 60
    quit 1
end
printf "DOWNWELL_PAUSE_VERIFY_READY\n"
shell touch .run/gdb-ready.marker
detach
quit
