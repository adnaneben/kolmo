# SPDX-License-Identifier: Apache-2.0
# Source from the untimed checks. One foreground job per invocation.
run() {
    for log in "$HOME"/Kolmo-Reviews/review-*/evidence/quiet-window.log; do
        [ -f "$log" ] || continue
        case $(tail -n 1 "$log") in
            *" end "*) ;;
            *) echo "Quiet window active or unknown" >&2; exit 75 ;;
        esac
    done
    nice -n 19 "$@"
}
