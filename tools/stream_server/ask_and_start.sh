#!/bin/zsh
# Asks whether to start the stream server. Run by macOS when you log in, once
# start_at_login.sh has set that up; it can be run by hand too.
here="${0:A:h}"
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
log="$HOME/Library/Logs/WiiFlowStreams.log"
command="python3 ${(qq)here}/stream_server.py"

# the texts go in as arguments: nothing in them is taken for AppleScript
dialog() {
	osascript - "$@" <<'END'
on run {theText, otherButton, mainButton}
	activate
	return button returned of (display dialog theText with title "WiiFlow streams" buttons {otherButton, mainButton} default button mainButton)
end run
END
}

# it runs already
if nc -z 127.0.0.1 8480 2>/dev/null; then exit 0; fi

answer=$(dialog "Start the stream server for WiiFlow's Stream button?" No Yes)
if [[ $answer != Yes ]]; then
	answer=$(dialog "The stream server is not running. To start it later, enter this in Terminal:

$command" "Copy Command" OK)
	[[ $answer == "Copy Command" ]] && print -rn -- "$command" | pbcopy
	exit 0
fi

mkdir -p "${log:h}"
started=$SECONDS
python3 "$here/stream_server.py" > "$log" 2>&1
result=$?
# ended at once: say why
if (( result != 0 && SECONDS - started < 10 )); then
	dialog "The stream server didn't start:

$(tail -n 3 "$log")

To try again, enter this in Terminal:

$command" "Copy Command" OK | grep -q Copy && print -rn -- "$command" | pbcopy
fi
exit 0
