set pagination off
target remote 127.0.0.1:2345
break downwellMenuEntryScrollReady
continue
if gDownwellGardenCompositeFailures != 0
    printf "Blitted garden composite differs from its CPU oracle\n"
    quit 1
end
printf "DOWNWELL_MENU_ENTRY_SCROLL_READY\n"
shell touch .run/gdb-ready.marker
detach
quit
