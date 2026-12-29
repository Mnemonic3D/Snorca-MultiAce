# /etc/hooks/lmd.d/40-ace-label.sh - sourced by /etc/init.d/S90lmd (busybox sh), like paxx12's own hooks.
# Loads libace-label.so into the stock touch-screen program so it shows "ACE" under each toolhead
# icon that multiACE drives from a connected ACE. Read-only; never changes /usr/bin/gui.
#
# Off switches (any one):
#   - file /home/lava/printer_data/config/extended/ace-label.disabled  (Fluidd/Mainsail: config/extended)
#   - [components] gui: helixscreen in extended2.cfg (the add-on is only for the stock screen)
#   - two screen crashes with the add-on loaded since boot (/run/snorca-ace-label-crash-2)
if [ "$1" = start ]; then
	ACE_LABEL_LIB=/usr/local/lib/libace-label.so
	ACE_LABEL_GUI=$(/usr/local/bin/extended-config.py get /oem/printer_data/config/extended/extended2.cfg components gui snapmaker 2>/dev/null)
	if [ -e /home/lava/printer_data/config/extended/ace-label.disabled ]; then
		logger -t ace-label "disabled by config/extended/ace-label.disabled"
	elif [ "$ACE_LABEL_GUI" = helixscreen ]; then
		logger -t ace-label "HelixScreen selected - not loading"
	elif [ -d /run/snorca-ace-label-crash-2 ]; then
		logger -t ace-label "screen crashed twice with the add-on - off until reboot"
	elif [ -f "$ACE_LABEL_LIB" ] && [ ! -L "$ACE_LABEL_LIB" ] && [ -r "$ACE_LABEL_LIB" ]; then
		ACE_LABEL_SUM=$(sha256sum "$ACE_LABEL_LIB" 2>/dev/null)
		case "${ACE_LABEL_SUM%% *}" in
			8703a1c8048ecce1a4ccd4575095bf9ac8b444e1471785cc5bcf62e186028402|afc335b687a88e0a604c51fd1263643826b613f2efe378a902897b4cd85959df|26a2be7825c509a6471b1bb0775bfd4e072a108eb78cdebc94180a30954aefe3)
				export LD_PRELOAD="${LD_PRELOAD:+$LD_PRELOAD:}$ACE_LABEL_LIB"
				logger -t ace-label "loading $ACE_LABEL_LIB into the screen program"
				;;
			*) logger -t ace-label "installed library checksum is unknown" ;;
		esac
	fi
	unset ACE_LABEL_LIB ACE_LABEL_GUI ACE_LABEL_SUM
fi
