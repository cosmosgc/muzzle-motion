import re
from pathlib import Path

Import("env")

env_file = Path(env.subst("$PROJECT_DIR")) / ".env"
if env_file.is_file():
    values = {}
    for raw_line in env_file.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        values[key.strip()] = value.strip().strip("'\"")

    password = values.get("PROTOGEN_AP_PASSWORD", "")
    if password:
        if not re.fullmatch(r"[A-Za-z0-9_-]{8,63}", password):
            raise ValueError(
                "PROTOGEN_AP_PASSWORD in .env must be 8-63 letters, digits, "
                "hyphens, or underscores"
            )
        encoded_password = "P" + password.encode("ascii").hex()
        env.Append(CPPDEFINES=[("PROTOGEN_AP_PASSWORD_HEX", encoded_password)])
