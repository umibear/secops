# Fixtures

Answers the tests feed to the parsers, in the shape each source sends.

| File | What it is |
|---|---|
| `thn.xml`, `krebs.xml`, `dr.xml`, `rec.xml`, `sa.xml` | Each site's RSS dialect, written for the tests. Every item is made up. |
| `atom.xml` | An Atom feed such as a user might add, written for the tests. Every entry is made up. |
| `oss.xml` | The oss-security feed from seclists.org: the subjects of public posts, with bodies and posters removed. |
| `advisories-npm.json` | [GitHub Advisory Database](https://github.com/advisories) records, CC BY 4.0, trimmed to the fields read. |
| `cisco.xml`, `fortinet.xml`, `paloalto.xml` | The shape of each vendor's advisory feed, down to its odd dates and escaping. Every advisory, id and CVE is made up. |
| `kev.json` | Entries of CISA's Known Exploited Vulnerabilities catalog, CC0. |
| `release.json` | The shape of GitHub's answer for a repository's latest release, with a made-up version. |
| `epss.json` | The shape of FIRST's EPSS API answer for one CVE, with made-up numbers. |
| `feodo.json` | Entries of abuse.ch's Feodo Tracker blocklist, CC0. |
| `infocon.json`, `ports.json` | SANS Internet Storm Center API answers, CC BY-NC-SA 4.0. |
| `ctf.json` | CTFtime API events, with descriptions removed. |
