# SecOps

A desktop security briefing: news, package advisories, CISA KEV, threat intel and
CTFs in one keyboard-driven window. C++ and Qt Quick, built the way Omarchy's own
apps are. What is planned is the open issues labelled `enhancement`.

`AGENTS.md` is a symlink to this file. Edit this one.

# This repository is public

Everything committed, every issue and every comment is read by strangers and kept
for good. Write each as the project speaking, not as a note to yourself.

- No one's real name, personal email address, machine name or home directory, in
  a file, a commit, an issue or a screenshot. The author of every commit is
  `umibear <120247381+umibear@users.noreply.github.com>`: check `git config
  user.email` before the first commit in a new clone.
- Nothing recorded from someone else goes in: no article text, no mailing-list
  post, no one's name or address from a feed. See Tests for fixtures.
- No secrets, tokens, internal addresses or private repositories' names.
- A commit, once pushed, is not rewritten: `master` is never force-pushed.

# Tracking

Problems and plans are tracked as GitHub issues on `umibear/secops`, through `gh`.
The issue list is the record of what is known to be wrong or still to do.

- An issue describes the app, as someone using it would meet it: a title saying
  what is wrong or wanted ("Text does not follow the desktop's text size"), then
  what happens, what should, and how to see it. Where in the code is welcome;
  how the problem was found, what was tried and who said what are not.
- One issue per problem, labelled `bug` or `enhancement`. Search first
  (`gh issue list --search`) rather than filing the same thing twice.
- Found a problem, open an issue before fixing it; several found at once become
  several issues there and then. Something small fixed in passing rides along in
  that commit and needs no issue.
- The commit that fixes it carries `Fixes #N`. Once it is pushed, check the issue
  closed (`gh issue view N`); never close one ahead of its fix landing.
- Not everything is an issue. A decision that is the owner's to make is asked in
  the conversation. A check not yet made ("not run on KDE") goes in the README's
  "Tested on", which says what has been. A note to self goes nowhere public.
- Decided against is closed as not planned, with the reason in one comment.
- A security flaw is never an issue. It is fixed and released first, and that
  release's notes say what it was under "Security". One that someone else
  reported is then published as an advisory too, with their credit; reports
  arrive privately, as `SECURITY.md` says. One found here needs no advisory.
- An issue or comment someone else wrote is answered, never edited.

# Commits

- One change per commit, one line per commit: an imperative subject of about 60
  characters saying what changed ("Fold oss-security threads by project").
- No body. The why belongs in the issue the commit closes. The only lines after the
  subject are trailers: `Fixes #N`, or `Refs #N` on a commit that is one step of an
  issue's work, and the co-author line.
- A commit that needs "and" in its subject is two commits.
- The subject names the change in plain, conventional words, as a changelog
  would: "Add an unread-only filter", "Fix the row menu's position". Nothing
  that reads as a note to self.
- A commit is something a reader of the history would look for. A screenshot
  retaken, a README line or a test for a change goes in that change's commit,
  never in one of its own.

# Runs without Omarchy

One binary serves Omarchy and every other Linux desktop, and decides which it is on
at run time, never at build time.

- Anything that reads Omarchy, Hyprland, `pacman` or Arch has a second path for a
  desktop without them, behind the same interface, written in the same commit.
- A feature is not done until it has been seen working with no Omarchy state: an
  empty `HOME` is enough for the window, a Debian or Fedora container for the rest.
- What a platform cannot do is said in the window ("not supported on this
  distribution"), never hidden and never faked.
- Detect a distribution by `ID_LIKE` as well as `ID` in `/etc/os-release`: Omarchy
  is `ID=omarchy`, `ID_LIKE=arch`.

# With no window

- `secops --fetch` and the window fetch through the same `Fetcher` and tell of
  what is new through the same `Announcer`; neither has a path of its own.
- Whoever is fetching holds `secops.lock` beside the database. A second fetcher
  for the same store stands back; it never waits and never fetches alongside.
- A notice is plain text from the network. A notification service that reads
  markup gets it escaped; the title is never markup.
- Nothing polls. A background fetch is a systemd timer's to start, and the
  window learns that one finished from the lock being released.

# Fetched content is untrusted

Everything shown comes from the network, so all of it is handled as untrusted input.

- Feed and API text is plain text: `textFormat: Text.PlainText` on anything that
  shows it, never rich text or HTML.
- Only `http` and `https` links are opened. Nothing fetched is ever run, used as a
  path, or put into a shell command or an SQL string; SQL takes bound values.
- No secrets in the repository or the store. A GitHub token is asked of `gh` at run
  time and kept in memory.

# Sources

- A source is added only after its terms have been read and allow an app like
  this one, and it goes into the README's table with its licence in the same
  commit. OpenPhish was taken out for this: its feed is for personal use only.
- A feed the user adds is the user's choice of source. It is handled as any
  other is: plain text, web links only, a polite client. An address with a
  password in it is refused, since the store keeps no secrets.
- Each copy of the app asks the sources itself. Nothing is fetched once and
  handed on, and no source's data is committed.
- What a source's licence asks is done where the data is shown: GitHub advisories
  open their record on github.com/advisories, CTFs open their CTFtime page.
- A lookup is asked for what the user opened, one thing at a time, and kept for
  a day: FIRST's EPSS API is for looking a score up, not for copying the scores.
- Be a polite client: one fetch per source per interval, a timeout on every
  request, and back off on 403 and 429 rather than retry.
- Requests say who is asking: `secops/<version>` and the repository's address,
  never a browser's name.

# Tests

- One test binary per area, listed in the `foreach` in `CMakeLists.txt`; one left
  out of that list never runs.
- No raw string literals in a file with `Q_OBJECT`: moc loses its place and the
  error is an undefined vtable at link time. `tests/fakes.h` has what tests share.
- `QFINDTESTDATA` takes a path from the repository root (`"tests/fixtures/kev.json"`).
  One relative to the test's own file passes here and fails in a package build,
  which rewrites the paths the compiler records.
- Tests that talk D-Bus serve their own names on a session bus of the tests'
  own, which `bin/test` starts from `tests/bus.conf`. That bus starts no
  services, so nothing of the desktop's answers a test or is started by one. A
  test binary run by hand wants the same: `dbus-run-session
  --config-file=tests/bus.conf -- build/store_tests`. No bus fails a test
  rather than skipping it.

- Tests never touch the network or the user's data. Fetchers are tested against
  answers under `tests/fixtures/`, and the store resolves its directory through
  one function that tests point at a temp directory.
- A fixture has the shape of the real answer and none of its authors' work: news
  items are made up, on `.example` hosts, and a mailing-list post keeps its
  subject and loses its body and its poster. Data under CC0 or CC BY (KEV, GitHub
  advisories, Feodo Tracker) may be kept as it came, trimmed.
  `tests/fixtures/README.md` says where each file is from.
- A new source arrives with its fixture and a test for the response it gets on a
  bad day: empty, truncated, an error page with status 200.

# Checking a change

- `bin/test` green, with no compiler or QML warnings.
- `bin/sanitize` green after any change to C++: the same tests, in a build that
  stops at a misuse of memory. CI runs both.
- `bin/fuzz` after any change to a parser: a minute of libFuzzer through every
  one of them, more with `bin/fuzz 600`. What a parser promises of the items
  it keeps is checked in `fuzz/parse_fuzz.cpp`, and a new promise is added
  there. An input it finds becomes a test in `tests/parse_tests.cpp` in the
  commit that fixes it.
- `/usr/lib/qt6/bin/qmllint --unqualified disable src/*.qml` after any QML change.
- Look at the window after any change to it, on the current theme, on a light one
  (`--theme catppuccin-latte`), and with an empty `HOME` for the fallback palette.
  Give it a store to show and keep it off the network:
  `XDG_DATA_HOME=<dir> omarchy agent look app -- ./build/secops --offline`, after one
  run without `--offline` and `--after 25` has filled that store. Never run the app
  from the shell; its window never closes.
- A change to what is followed without Omarchy is looked at as another desktop
  would show it, light and with an accent: `bin/fake-portal` says how.
- A change to the build, the dependencies or anything loaded at run time (a Qt
  module, a plugin, a QML import) is tried as an AppImage before it is called
  done: `gh workflow run release.yml` builds one, starts it on Debian and Fedora
  and publishes nothing. A change to how a release is published is tried with
  `-f attest=true`, which runs every step of it but the publishing.

# Versioning

- The version lives in `src/main.cpp` and nowhere else.
- One bump per body of work, as its own commit named `Bump to X.Y.Z`, the last
  commit of the work it covers. A fix is a patch; a new capability or a deliberate
  change of behaviour is a minor.
- A release is the tag `vX.Y.Z` on a bump commit. The AppImage is built from the
  tag, so no tag without a green `bin/test`.
- Pushing the tag is the release: `.github/workflows/release.yml` builds the
  AppImage with `bin/appimage` and publishes it with its checksum and a build
  attestation. It refuses a tag that is not the version the app reports. The Qt
  it carries and the packaging tools are pinned there and in `bin/appimage`;
  moving one is its own commit.
- A workflow names each action by the commit it was read at, with the version
  in a comment beside it, never by a tag that can be moved. Dependabot opens a
  pull request when one has a newer release. That is a reminder: the action is
  read at its new commit, the pin moved in a commit of its own, and the pull
  request closed.
- The AppImage hands Qt and other libraries on, so it carries their licences:
  `packaging/THIRD-PARTY.md` and `packaging/licenses/`. A library added to the
  image is added there in the same commit.

# Documenting

- Keep the README up to date: what the app does, its shortcuts in a table, its
  sources and their terms, how to install and build it, and what it has been
  tested on.
- The screenshot is taken from a store filled with the fixtures, so it shows
  no one's headlines and no one's data.
