# Windows update channel migration

The current public channel remains version 1 until a signed installer has passed release verification and physical upgrade acceptance. Version 2 is an opt-in migration for a future stable release; it describes a signed NSIS installer instead of a portable ZIP.

Format (UTF-8, LF or CRLF, lowercase hex digest):

```
LJEQ-WINDOWS-2
<major.minor.patch>
<one line of release notes>
<64 lowercase SHA-256 hex digits>
```

The client derives the filename LJ-EQ-Studio-<version>-x64-Setup.exe and checks availability. This phase opens a browser download only; it does not authenticate, elevate or run the package. The SHA-256 shown is channel metadata, not independent proof of authenticity. Do not change the public channel until a compatible client is distributed, a trusted publisher certificate is established, and the signed package is independently verified. Existing version-1 clients do not understand version 2.

Local QA remains unsigned and must not be uploaded as stable. No changes to audio drivers, APO, profiles, or automatic installation are included in this phase.
