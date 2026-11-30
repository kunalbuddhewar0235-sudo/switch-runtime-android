# Termux Remote Build Agent — restricted inspection mode

Foreground Termux agent polls GitHub issue #11 for allowlisted project actions and posts bounded logs as comments.

## Actions
- `status`: report environment, Git state and tool versions.
- `inspect`: read only fixed project-file groups (`build`, `native`, `agent`, `jni`).
- `git_diff`: report Git status, whitespace errors, diff summary and selected source/config diffs.
- `native_configure`: configure the Android NDK CMake build.
- `native_build`: build after configuration.
- `build_apk`: invoke the repository Gradle wrapper for the debug APK.

Examples to post as comments on issue #11:
```
/agent {"action":"status","request_id":"phone-check-001"}
/agent {"action":"inspect","file":"native","request_id":"inspect-native-001"}
/agent {"action":"git_diff","request_id":"diff-001"}
```

## Safety boundaries
- Only comments from the configured trusted GitHub login are considered.
- No arbitrary shell, caller-supplied command, arbitrary file path, script execution, file editing, branch switching, commits, pushes, merges, APK installation, or settings changes.
- `inspect` accepts only the four fixed file groups listed above.
- `git_diff` runs fixed Git read-only commands and limits output.
- Use a fine-grained token limited to this repository with Issues read/write permission and an expiry. Never paste the token into ChatGPT or GitHub comments.
- Commands run only in the configured checkout.
- The agent is a foreground process; Android may stop it when Termux is backgrounded. Ctrl-C stops it. No public port or network tunnel is opened.

## Install / update on Termux
Copy `agent.py` to `~/switch-runtime-agent/agent.py` and run `chmod 700` on it. For an update, stop the old agent with Ctrl-C, then fetch this branch's script and restart it. Do not print or share the token.

```bash
mkdir -p "$HOME/switch-runtime-agent"
curl -fsSL "https://raw.githubusercontent.com/kunalbuddhewar0235-sudo/switch-runtime-android/termux-agent-inspection-v2/tools/termux-agent/agent.py" -o "$HOME/switch-runtime-agent/agent.py"
chmod 700 "$HOME/switch-runtime-agent/agent.py"

read -rsp 'GitHub token: ' TERMUX_AGENT_TOKEN; echo
export TERMUX_AGENT_TOKEN
export TERMUX_AGENT_TRUSTED_USER='YOUR_GITHUB_LOGIN'
export TERMUX_AGENT_REPO='kunalbuddhewar0235-sudo/switch-runtime-android'
export TERMUX_AGENT_ISSUE='11'
export TERMUX_AGENT_PROJECT="$HOME/switch-runtime-android"
python "$HOME/switch-runtime-agent/agent.py"
```

Polling defaults to 20 seconds. Optional: `TERMUX_AGENT_POLL_SECONDS`, `TERMUX_AGENT_MAX_SECONDS`, `TERMUX_AGENT_STATE`.

The local agent must be running and connected to the internet to receive a queued request. This is not an unrestricted live shell.
