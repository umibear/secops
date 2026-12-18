.pragma library

// How long ago, in the largest unit that fits: 5m, 3h, 2d. `t` and `now` are
// seconds since the epoch. The units are units and stay as they are.
function span(seconds) {
    var s = Math.max(0, seconds)
    if (s < 3600)
        return Math.floor(s / 60) + "m"
    if (s < 86400)
        return Math.floor(s / 3600) + "h"
    return Math.floor(s / 86400) + "d"
}

// A large count in three or four characters: 342K, 1.2M.
function compact(n) {
    if (n >= 1000000)
        return (n / 1000000).toFixed(1) + "M"
    if (n >= 1000)
        return Math.round(n / 1000) + "K"
    return "" + n
}

// Which theme color a severity is shown in: critical 4 down to low 1.
function severityColor(rank, colors) {
    return rank >= 4 ? colors.red : rank === 3 ? colors.orange : rank === 2 ? colors.yellow : colors.muted
}
