sudo pkill -x dmesg
pid=$(pgrep -u "$UID" -x usbkeyd)
if [[ -z "$pid" ]]; then
    echo "Protection is already stopped"
    exit 0
fi

if kill -TERM "$pid"; then
    tail --pid="$pid" -f /dev/null
    echo "Protection stopped"
else
    echo "Could not stop usbkeyd" >&2
    exit 1
fi