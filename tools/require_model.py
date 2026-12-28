"""Codex project policy for prompt submission and tool calls."""

import json
import re
import sys

REQUIRED_MODEL = "gpt-6.3-astra"
# Codex reports shell calls as Bash. Only headless operations are permitted.
SHELL = {"Bash", "exec_command", "shell", "shell_command", "write_stdin"}
SUPPORT = {
    "apply_patch",
    "mcp__codex_app__read_thread",
    "mcp__codex_app__list_threads",
    "request_user_input",
    "request_user_input_async",
    "send_message_to_user_async",
    "request_permissions",
    "permissions__request_permissions",
    "message_user__request_user_input_async",
    "message_user__send_message_to_user_async",
}
# Catch common attempts to drive a GUI through a shell. This cannot audit
# arbitrary code in external scripts. The project rule also applies to those.
GUI_COMMAND = re.compile(
    r"(?i)@oai/sky|\b(?:pyautogui|pywinauto|pynput|playwright|selenium|"
    r"xdotool|ydotool|autohotkey|sendkeys|sendinput|setcursorpos|"
    r"uiautomationclient|mouse_event|keybd_event|copyfromscreen)\b"
)


def refusal(stream):
    try:
        event = json.load(stream)
    except (ValueError, OSError, RecursionError):
        return "Invalid Codex event."
    if not isinstance(event, dict) or event.get("model") != REQUIRED_MODEL:
        return f"Active model missing or mismatched. Select {REQUIRED_MODEL}."
    name = event.get("hook_event_name")
    if name == "UserPromptSubmit":
        return None
    if name != "PreToolUse":
        return "Unknown Codex event."
    tool = event.get("tool_name")
    if isinstance(tool, str) and tool in SUPPORT:
        return None
    if isinstance(tool, str) and tool in SHELL:
        args = event.get("tool_input")
        if isinstance(args, dict):
            command = args.get("command") or args.get("cmd") or args.get("chars")
            if isinstance(command, str) and not GUI_COMMAND.search(command):
                return None
    return "Command line only. No desktop or browser control. Ask the user if blocked."


if __name__ == "__main__":
    reason = refusal(sys.stdin.buffer)
    if reason:
        # Do not echo prompts, command lines, or tool arguments.
        print(f"R680A: blocked. {reason}", file=sys.stderr)
        sys.exit(2)
