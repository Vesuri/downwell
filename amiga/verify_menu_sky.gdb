set pagination off
set confirm off
target remote 127.0.0.1:2345
break downwellMenuSkyCovered
continue
if gDownwellGardenCompositeFailures != 0
    printf "Blitted sky-cover composite differs from its CPU oracle\n"
    quit 1
end
printf "DOWNWELL_MENU_SKY_COVERED\n"
shell touch .run/gdb-ready.marker
detach
quit
