# Edits the custom virtual cockpit UI's page file (instruments.conf).
# A page line ends in "#id=NAME". A removed page keeps its line with the word
# "hidden" at the end of the fifth field, so the overview still shows it.
#
#   awk -v mode=list -f pages.awk FILE                 id, state and label per page
#   awk -v mode=visible -f pages.awk FILE              how many pages are on the roller
#   awk -v mode=add -v id=NAME -f pages.awk FILE       FILE with page NAME on the roller
#   awk -v mode=remove -v id=NAME -f pages.awk FILE    FILE with page NAME hidden
#   awk -v mode=keep -f pages.awk OLD NEW              NEW with the pages hidden in OLD hidden
# Plain POSIX awk: it runs on the head unit.

function trim(s) { sub(/^[ \t]+/, "", s); sub(/[ \t\r]+$/, "", s); return s }
function cut(line) {
    i = index(line, "#")
    if (i) { content = substr(line, 1, i - 1); comment = substr(line, i) } else { content = line; comment = "" }
}
function page_id(c) {
    if (match(c, /#id=[A-Za-z0-9_-]+/)) return substr(c, RSTART + 4, RLENGTH - 4)
    return ""
}
function is_page(c) { return index(c, "|") > 0 && trim(c) != "" }
function is_hidden(c,   t) { t = " " c " "; gsub(/\|/, " ", t); return t ~ /[ \t]hidden[ \t]/ }
function hide(c,   n, t) {
    c = trim(c)
    t = c; n = gsub(/\|/, "|", t)
    while (n < 4) { c = c " |"; n++ }
    return c " hidden"
}
function unhide(c) {
    c = " " c " "
    while (c ~ /[ \t]hidden[ \t]/) sub(/[ \t]hidden[ \t]/, " ", c)
    return trim(c)
}
function out(c, cm) {
    if (cm == "") print c
    else printf "%-48s %s\n", trim(c), cm
}

mode == "keep" && FNR == NR {
    cut($0)
    if (is_page(content) && is_hidden(content) && page_id(comment) != "") was_hidden[page_id(comment)] = 1
    next
}
{
    cut($0)
    pid = page_id(comment)
    if (mode == "list") {
        if (is_page(content) && pid != "") {
            split(content, f, "|")
            printf "  %-10s %-4s %s\n", pid, (is_hidden(content) ? "off" : "on"), trim(f[1])
        }
        next
    }
    if (mode == "visible") { if (is_page(content) && !is_hidden(content)) n_visible++; next }
    if (is_page(content) && pid != "" &&
        ((mode == "remove" && pid == id && !is_hidden(content)) || (mode == "keep" && was_hidden[pid] && !is_hidden(content)))) {
        out(hide(content), comment); next
    }
    if (mode == "add" && is_page(content) && pid == id && is_hidden(content)) { out(unhide(content), comment); next }
    print
}
END { if (mode == "visible") print n_visible + 0 }
