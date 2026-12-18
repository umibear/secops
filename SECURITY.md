# Security Policy

## Supported versions

Security fixes are made to the latest release.

## Reporting a vulnerability

Please report security problems privately rather than in a public issue: open
the repository's **Security** tab and choose **Report a vulnerability**, or go
to <https://github.com/umibear/secops/security/advisories/new>.

Include the version (`secops --version`), the steps to reproduce the problem and
what it allows. A sample feed or API response that triggers it helps the most.

Reports are answered as soon as possible. A fix is released before the details
are published, and you are credited in the advisory unless you prefer otherwise.

## Scope

SecOps displays content fetched from third-party feeds and APIs and treats all
of it as untrusted input. Reports of particular interest:

- fetched content that leads to code execution, or to reading or writing files
  outside the app's own database
- fetched content shown as anything other than plain text
- a link that opens something other than an `http` or `https` address
- data sent to a host that the README does not list
