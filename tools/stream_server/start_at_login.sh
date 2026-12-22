#!/bin/zsh
# Has macOS ask at each login whether to start the stream server (ask_and_start.sh).
#   ./start_at_login.sh            sets it up, from where this folder is now
#   ./start_at_login.sh --remove   takes it away again
here="${0:A:h}"
name=wiiflow.stream-server
plist="$HOME/Library/LaunchAgents/$name.plist"

if [[ $1 == --remove ]]; then
	rm -f "$plist"
	echo "Removed: macOS doesn't ask any more. A server that runs goes on until the next logout."
	exit 0
fi

mkdir -p "${plist:h}"
rm -f "$plist"
plutil -create xml1 "$plist" &&
plutil -insert Label -string "$name" "$plist" &&
plutil -insert ProgramArguments -array "$plist" &&
plutil -insert ProgramArguments -string /bin/zsh -append "$plist" &&
plutil -insert ProgramArguments -string "$here/ask_and_start.sh" -append "$plist" &&
plutil -insert RunAtLoad -bool true "$plist" &&
plutil -insert ProcessType -string Interactive "$plist" || exit 1
echo "Set up: macOS asks at the next login. To be asked now: ${(qq)here}/ask_and_start.sh"
