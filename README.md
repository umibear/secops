# SecOps

![SecOps showing headlines, advisories, exploited CVEs, threat intel and CTFs](docs/screenshot.png)

A desktop security briefing in one keyboard-driven window: security news on the
topics you pick, advisories for your ecosystems and your network vendors, the
CVEs being exploited right now, the day's threat levels and the CTFs coming up.

- **Headlines** from six sources, filtered by topic and by your own words. The
  oss-security list always shows, with replies folded into their thread and a
  project's CVEs into one row. Any of the six can be turned off, and RSS or
  Atom feeds of your own added: theirs show whole.
- **Package advisories** from GitHub, one row per package with its worst
  severity and whether a fix exists. PHP and Node are on to begin with;
  Python, Go, Rust and Java are a click away.
- **Network vendors' own advisories**, for those who run their gear: Cisco,
  Fortinet and Palo Alto Networks, each off until turned on.
- **Exploited in the wild**: CISA's catalog, newest first, with the date to
  patch by and a mark for ransomware use.
- **A watchlist** of the vendors, products and words you care about. A row in
  any pane that names one is marked and counted at the top, and its headlines
  show whatever the topics are.
- **A CVE's details**: what CISA says about it and asks to be done, how likely
  FIRST's EPSS holds its exploitation, and every advisory, thread and headline
  that names it, each a key away.
- **Threat intel**: the SANS infocon level, the most attacked ports and the
  botnet servers online.
- **CTFs** in the next two weeks, in your own time zone.

Everything is kept in a local database, so what you have read stays read, what
you chose stays chosen, and a search reaches the whole of it, the full CISA
catalog included. A wide window
stands three columns side by side: headlines, advisories, and a third that
shows the exploited CVEs, the threat intel or the CTFs, whichever its title
was last told. A narrow one shows one pane with tabs.

## Shortcuts

| Key | Action |
|---|---|
| `↓` `↑` or `J` `K` | Move in the list |
| `Home` `End` or `G` `Shift+G` | Go to the first or the last |
| `Tab` `Shift+Tab`, `←` `→`, `1`–`5` | Change pane |
| `Return` | Open in the browser, unfold a group, or show an exploited CVE's details |
| `O` | Open in the browser |
| `D` | Show the details of the CVE a row names |
| `C` `Shift+C` | Copy the row's link, or the id of the CVE it names |
| `Space` | Mark read or unread |
| `A` | Mark the whole pane read |
| `Shift+A` | Mark every pane read |
| `U` | Show only what is unread, or everything |
| `/` | Search everything |
| `F` | Choose topics, your watchlist, ecosystems and vendors |
| `S` | Choose the sites, and add feeds of your own |
| `R` | Fetch what is new |
| `?` | Show or hide the shortcuts |
| `Q` | Quit |

With the mouse, a click selects a row, a double click opens it, and a right
click offers the rest: the details, copying, marking read.
No row is marked as selected until a key or a click chooses one, and the mark
goes again after a minute's rest, so a list being read shows plainly what is
unread. The first key then shows where the selection is, and the next acts.
The main keys stand along the bottom of the window, to press or to click, and
a button at the top marks everything read. The
window opens at the size and on the pane it was closed with, and starting
SecOps again brings the open window forward instead of opening a second.

## Sources

| Pane | Source | Asked | Terms |
|---|---|---|---|
| Headlines | [The Hacker News](https://thehackernews.com), [Krebs on Security](https://krebsonsecurity.com), [Dark Reading](https://www.darkreading.com), [The Record](https://therecord.media), [Security Affairs](https://securityaffairs.com) | every 30 minutes | Their public RSS feeds. SecOps shows the headline and opens the article on the site. |
| Headlines | [oss-security](https://seclists.org/oss-sec/) | every 30 minutes | The list's RSS feed at seclists.org. |
| Headlines | Feeds you add yourself | every 30 minutes | Yours to choose: any RSS or Atom feed. SecOps asks it from your machine, shows its headlines and opens the articles on their site. |
| Advisories | [GitHub Advisory Database](https://github.com/advisories) | hourly, per ecosystem turned on | CC BY 4.0. Each row opens its record there. |
| Advisories | [Cisco](https://sec.cloudapps.cisco.com/security/center/publicationListing.x) security advisories, when turned on | hourly | Cisco's RSS feed, free for non-commercial use with attribution and without the advisories' full text. Each row names Cisco Systems, Inc. and opens the advisory on cisco.com. |
| Advisories | [Fortinet](https://www.fortiguard.com/psirt) PSIRT advisories, when turned on | hourly | The RSS feed Fortinet's PSIRT policy offers for following its advisories. Each row opens the advisory on fortiguard.fortinet.com. |
| Advisories | [Palo Alto Networks](https://security.paloaltonetworks.com) security advisories, when turned on | hourly | The RSS feed its advisories site offers for subscribing. Each row opens the advisory there. |
| Exploited | [CISA Known Exploited Vulnerabilities](https://www.cisa.gov/known-exploited-vulnerabilities-catalog) | hourly | CC0. SecOps is not endorsed by CISA. |
| A CVE's details | [EPSS](https://www.first.org/epss) by FIRST | when a CVE's details are opened, once a day per CVE | Free to use, with attribution. See EPSS at https://www.first.org/epss. |
| Intel | [SANS Internet Storm Center](https://isc.sans.edu) | every 30 to 60 minutes | CC BY-NC-SA 4.0. |
| Intel | [Feodo Tracker](https://feodotracker.abuse.ch) by abuse.ch | hourly | CC0. |
| CTFs | [CTFtime](https://ctftime.org) | every 3 hours | Its API. Each row opens the event there. |
| A newer version | This repository's [releases](https://github.com/umibear/secops/releases) on GitHub | once a day | GitHub's API. The window says when a newer SecOps is out and opens its page; nothing is downloaded. |

The data belongs to these sources, and SecOps is affiliated with none of them.
No account or key is needed. Each copy of SecOps asks the sources itself, from
your machine: there is no SecOps server, and nothing about you is sent beyond
the request. Requests say they come from SecOps and link here.

A source is never asked more often than its interval, is asked only whether
anything changed when it supports that, and is left alone for a while when it
says to slow down. A source that could not be read is named at the bottom of the
window.

## Run

```sh
secops             # the briefing
secops --offline   # what is stored, fetching nothing
secops --fetch     # fetch what is due with no window, notify, and exit
secops --status    # the threat level and unread counts, as JSON
secops --install   # add SecOps to the app launcher; --uninstall removes it
```

The database is `~/.local/share/secops/secops.db`. Nothing else is written, and
nothing is sent anywhere but the requests to the sources above.

## In the background

SecOps notifies of a CVE newly added to CISA's catalog and of anything new that
names a word on your watchlist, while its window is open but not the one in
front. A checkbox in the filters turns that off.

To hear of them with the window closed, turn on the timer that runs
`secops --fetch` every half hour:

```sh
systemctl --user enable --now secops-fetch.timer
```

`cmake --install` and `--install` both put the timer where systemd finds it.
A fetch keeps to the same intervals as the window, tells of what is new since
the last one, and leaves the fetching to the window while one is open. A
source's first answer, with its whole backlog, is never announced.

`secops --status` prints what is waiting, for a bar or a script to show. The
counts are of unread rows, as the window shows them:

```json
{"advisories":4,"exploited":5,"headlines":15,"level":"green","watched":1}
```

## Install

**Any Linux desktop**: download `SecOps-<version>-x86_64.AppImage` from the
[releases](https://github.com/umibear/secops/releases), make it executable and
run it. It carries its own Qt and needs nothing installed, on a distribution
from 2022 or later (glibc 2.35: Ubuntu 22.04, Debian 12, Fedora 36).

```sh
curl -LO https://github.com/umibear/secops/releases/download/v<version>/SecOps-<version>-x86_64.AppImage   # or from the page
chmod +x SecOps-*.AppImage
./SecOps-*.AppImage               # try it
./SecOps-*.AppImage --install     # keep it, in the app launcher with its icon
```

`--install` copies the AppImage to `~/.local/share/secops/SecOps.AppImage` and
writes a launcher entry and the background timer's units under
`~/.local/share`, all running that copy, so the download can be deleted
afterwards. To update, download the newer one and run its `--install`: it
replaces the copy, and the window's notice of a newer version says so.
`--uninstall` takes out the copy and the rest, and leaves the database; turn the
timer off first if it is on.

Each release carries a `SHA256SUMS` file and a build attestation, to check a
download against before running it:

```sh
sha256sum --check --ignore-missing SHA256SUMS                   # the file arrived whole
gh attestation verify SecOps-*.AppImage --repo umibear/secops   # and was built here, from this source
```

A file of 0 bytes is a download that stopped at GitHub's redirect: `curl` needs
`-L` to follow it.

**Arch and Omarchy**: build from source as below; `cmake --install` puts it in
the app launcher.

## On Omarchy and elsewhere

On Omarchy, SecOps follows the theme, the language and the window rounding, all
live. On any other desktop it follows what that desktop says instead: light or
dark and the accent color from the settings portal (GNOME, KDE and the rest
answer it), and the system's language and formats. With neither, it is dark
with a yellow accent, in English.

Its text follows the desktop's text size on both: `omarchy display text size` on
Omarchy, the text scaling setting on GNOME and the desktops that share it.

## Build

SecOps is C++ and Qt Quick, built with CMake. It needs Qt 6.5 or later (base,
declarative, SVG, Wayland), `cmake`, `make` and a C++20 compiler.

```sh
bin/build                                  # build/secops
bin/test                                   # the tests, offscreen and offline
bin/sanitize                               # the same tests under the address and undefined-behavior sanitizers
bin/fuzz                                   # a minute of fuzzing the parsers; needs Clang
cmake --install build --prefix ~/.local    # into the app launcher
bin/appimage                               # dist/SecOps-<version>-x86_64.AppImage
```

An AppImage runs where glibc is at least as new as where it was built, so the
released one is built on Ubuntu 22.04 by the release workflow, which also
starts it on Debian and Fedora before publishing.

Every build is hardened, whatever the distribution's compiler does by default:
stack protectors, checked standard containers, and a relocation table that is
read-only once the app has started. `-DSECOPS_HARDENING=OFF` builds without.

## Tested on

- Omarchy, where it is developed.
- Debian 12 and Fedora: every release's AppImage is started there before it is
  published.
- Notifications against the notification specification, not yet on each
  desktop's own service.

It has not yet been run in a GNOME or KDE session. If you do, an issue saying
what worked and what did not is welcome.

## Contributing

Bugs and ideas go to the [issues](https://github.com/umibear/secops/issues).
A security problem goes through [a private report](SECURITY.md) instead.
A pull request is one change with `bin/test` passing; `CLAUDE.md` has the rules
the code is held to.

SecOps follows the desktop's language and speaks English so far. A translation
is a copy of `src/i18n/en.json` named for the language (`fi.json`, `pt-BR.json`)
with the values translated; `bin/test` checks it against the English one.

## License

MIT, in `LICENSE`. The AppImage also carries Qt under the LGPL and the other
libraries it runs on; `packaging/THIRD-PARTY.md` lists them.
