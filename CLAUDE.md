# Rohan hook projects

Two repos edited together: `C:\Users\anden\OneDrive\Documents\RohanMapServ_Hook` (server) and `C:\Users\anden\OneDrive\Documents\RohanClient_Hook` (client).

## Skills (personal, in `~/.claude/skills`)
Use them: `rohan-map` (where things are), `rohan-feature-workflow`, `rohan-deploy-and-test`, `rohan-reverse-engineering`, `rohan-bin-data`, `rohan-ui-assets`, `rohan-security-review`.

## Always
- Work in place in these two folders. No git worktrees, copies or new project folders. Exception: the from-source Linux server lives in `E:\00_Adrian\ROHANPS\projectAlphaROHAN`.
- `shared/*Protocol.h` and `FeaturePacket.h` are mirrored in both repos: edit both together.
- New features are off by default in config. Server and client halves deploy together.
- Confirm the target folder before installing into a game folder (played client is `E:\00_Adrian\ROHANPS\NovaROHAN`), and back up first.
- Never claim a feature works without an in-game result: say "built, tests pass, in-game pending".
- Commit or push only when asked.
- At the end of a feature or investigation, update the matching skill with stable verified facts (see the close-out section in `rohan-feature-workflow`). Status goes in memory, not skills.
