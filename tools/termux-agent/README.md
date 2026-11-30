# Termux Remote Build Agent — secure mode

Foreground Termux agent polls GitHub issue #11 for allowlisted build actions and posts logs as comments.

## Safety
- Allowed actions: `status`, `native_configure`, `native_build`, `build_apk` only.
- No arbitrary shell, user-supplied args, scripts, file paths, branch switches, commits, pushes, merges, APK installation, or settings changes.
- Only comments from the configured GitHub login are considered.
- Use a fine-grained token limited to this repository with Issues read/write only and an expiry. Never paste the token into ChatGPT or GitHub comments.
- Commands run only in the configured checkout.

## Install on Termux
Copy `agent.py` to `~/switch-runtime-agent/agent.py` and run `chmod 700` on it. Create a fine-grained token for this repository with Issues read/write permission. Then:

```bash
read -rsp 'GitHub token: ' TERMUX_AGENT_TOKEN; echo
export TERMUX_AGENT_TOKEN
export TERMUX_AGENT_TRUSTED_USER='YOUR_GITHUB_LOGIN'
export TERMUX_AGENT_REPO='kunalbuddhewar0235-sudo/switch-runtime-android'
export TERMUX_AGENT_ISSUE='11'
export TERMUX_AGENT_PROJECT="$HOME/switch-runtime-android"
python ~/switch-runtime-agent/agent.py
```

Keep Termux foregrounded initially; Android may stop background processes. Ctrl-C stops the agent. No public port or tunnel is needed.

## Queue
Issue: https://github.com/kunalbuddhewar0235-sudo/switch-runtime-android/issues/11
Post a comment like: `/agent {"action":"status","request_id":"check-001"}`

Actions: `status`, `native_configure` (Android NDK required), `native_build` (after configure), `build_apk` (Android SDK/NDK and Gradle dependencies required). APK remains on the phone.

Polling defaults to 20 seconds. Optional: `TERMUX_AGENT_POLL_SECONDS`, `TERMUX_AGENT_MAX_SECONDS`, `TERMUX_AGENT_STATE`.
