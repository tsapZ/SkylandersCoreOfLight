# Code signing policy

Not signed yet, the application is on its way. Once it is accepted:

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

- What gets signed: the Windows launcher, its setup and its portable ZIP, built on GitHub's own machines
  ([the workflow](../.github/workflows/windows-build.yml)) from this repository and
  [the program behind Play together](https://github.com/tsapZ/CoreOfLight-PlayTogether).
- What doesn't: the setups of the six games. They are separate downloads with code converted from the original games, so they are
  not open source as a whole. The launcher downloads them from their own GitHub releases when you ask for it.
- Committers, reviewers and approvers: [tsapZ](https://github.com/tsapZ). Pull requests by others are read and tested before they go in,
  and every signing request is approved by hand.

## Privacy

Core of Light has no accounts, no ads and no telemetry. These are its connections to the internet:

- **GitHub:** the launcher asks the releases of this project for new versions (setting *Check for updates*) and downloads what you choose to install. GitHub sees your IP
  address, as with any download ([GitHub's privacy statement](https://docs.github.com/en/site-policy/privacy-policies/github-general-privacy-statement)).
- **Play together** (only while you use it): both players' PCs connect directly to each other, so each side learns the other's IP address.
  To find the way through the routers, a server of Cloudflare is asked for your public address
  ([Cloudflare's privacy policy](https://www.cloudflare.com/privacypolicy/)). Picture, sound and controller input go from PC to PC, encrypted.
- **Discord status:** if Discord runs on your PC, the games can tell it which game and Skylander you play. You can switch it off.

Problem reports are files on your PC. They go nowhere unless you send them to somebody yourself.
