# Security and privacy

## Report a vulnerability privately

Aureon handles local media, saved projects and optional provider credentials. Treat unexpected network activity, unintended uploads, access to files outside a project, unsafe media handling, credential exposure and repeated download checksum failures as security reports.

Use [Report a vulnerability](https://github.com/MatthewLopez1990/Aureon.video/security/advisories/new) on GitHub. Only you and the maintainer can see the report. If you cannot use it, open a minimal issue asking for a private route, and leave out the details, files and reproduction steps until you have one.

Include the Aureon version, operating system, architecture, observed impact and the smallest safe reproduction with generated media. Remove personal paths, prompts, receipts, service URLs containing tokens and account details. Keep untrusted projects and media out of public issues.

## Keep a project safe

- Download only from the [repository releases](https://github.com/MatthewLopez1990/Aureon.video/releases). Check the [signing status and checksum instructions](docs/INSTALL.md) for the exact version you use.
- Keep a separate backup of the whole project and any linked originals. Use disposable copies when testing an upgrade.
- Review a portable copy before sharing. Project history can include prompts, images, unused takes, account labels and provider receipt IDs. Export an MP4 when the recipient only needs the movie.
- On Mac the app asks GitHub for its latest release and downloads new versions, even while online access is off. It sends nothing about you or your projects. An update must match the release checksum and carry the maintainer’s Developer ID signature and Apple’s notarization before it can replace the app. Turn this off in **Check for Updates**.
- Online access is off initially and remembers your choice on this device. Checking a key sends it to the selected service without project material. Keep passwords, browser cookies, session tokens and developer credentials out of scripts, prompts and account labels.
- Use official installations of Codex and Claude Code. Each manages an Aureon-specific profile. Signing out offline removes the link locally and can leave the provider session active. Review the provider’s sessions, extra spending settings and managed policies if needed. Clipboard managers or system sync may retain copied prompts.
- Enable a connection only when you intend to use it. Store keys through **Connections**. A local budget cannot enforce a provider’s billing policy. See [account and cost controls](docs/PROVIDERS.md#what-approval-covers).
- If a real key appears in a report or repository, revoke or rotate it at the provider. Remove it from the app and notify the maintainer privately. Editing a post alone does not invalidate a credential.

## Scope

Include the affected version in every report. Fixes go into the latest release and the default branch. The optional broker is a separate deployment. Reports about a deployed provider account or its billing should also go to that account’s operator.
