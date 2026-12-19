# Contributing to frieNDS

Thank you for helping! frieNDS is a small hobby community, and testers matter most right now.

### Easy ways to help (no code needed)

- **Test on a real RG DS / RG DS Plus** and tell us what happens, good or bad.
- **Report bugs** with the [bug template](../../issues/new/choose). Include the logs it asks for. Never paste passwords, API keys or verification codes.
- **Fix a translation.** There are 10 languages. Native speakers are the best reviewers. Use the translation template, or edit the text in `source/languages.py` and send a pull request.
- **Share ideas** in [Discussions](../../discussions): avatar items, theme colours, features.

### Code and art

1. Open an issue or a discussion first for anything bigger than a small fix, so nobody works in vain.
2. Fork the repository (the license allows forks for this purpose), make a branch, change one thing at a time.
3. C code lives in `source/libfrieNDS`; keep it free of new dependencies and test it on a PC before you send it. Python is standard library only (`device/sync.py`). Code identifiers and comments are in English.
4. Keep the app light: the shelf must stay smooth and startup fast on the RG DS.
5. Send a pull request that says what changed and how you tested it.

### How contributions are licensed

frieNDS is source-available under the [frieNDS Source-Available License](LICENSE). By sending a contribution you agree to section 5 of that license: you wrote it (or have the right to share it), you keep your copyright, and you give the owner a perpetual, irrevocable, royalty-free license to use, modify, distribute and relicense it, including commercially and under open-source licenses. Do not send code, art or models that belong to someone else (for example Nintendo or Mii assets).

### Conduct

Be kind and patient. No harassment, no hate, no sharing of ROMs or BIOS files. Maintainers may remove comments and block people who break these rules.

### Security

Found a security problem (for example a way to link someone else's account)? Please do **not** open a public issue. Write to friendsprojectemu@gmail.com.
