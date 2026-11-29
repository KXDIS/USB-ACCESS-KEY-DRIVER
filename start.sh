#check if already running
if pgrep -x usbkeyd > /dev/null; then
    echo "Protection is already running"
    exit 0
fi

make 
make daemon 

sudo rmmod usbkey
sudo dmesg -C 
sudo -v 

sudo dmesg -w | grep --line-buffered usbkey &

config_file="$(dirname -- "${BASH_SOURCE[0]}")/usb.conf"
VID=""
PID=""
SERIAL=""

while IFS='=' read -r name value || [[ -n $name ]]; do
    case "$name" in
        VID)    VID="$value" ;;
        PID)    PID="$value" ;;
        SERIAL) SERIAL="$value" ;;
    esac
done < "$config_file"

if [[ -z $VID || -z $PID || -z $SERIAL ]]; then
    echo "Missing VID, PID, or SERIAL in $config_file" >&2
elif sudo insmod usbkey.ko vid="$VID" pid="$PID" serial="$SERIAL"; then
    ./usbkeyd "$VID" "$PID" "$SERIAL" &
fi


