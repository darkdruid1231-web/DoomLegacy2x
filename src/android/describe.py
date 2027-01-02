"""Names a build for the app that looks for newer ones: describe.py <number> <commit> <apk>"""

import hashlib
import json
import os
import sys

number, commit, apk = sys.argv[1:]
with open(apk, "rb") as f:
    data = f.read()
print(
    json.dumps(
        {
            "build": int(number),
            "commit": commit,
            "apk": os.path.basename(apk),
            "size": len(data),
            "sha256": hashlib.sha256(data).hexdigest(),
        }
    )
)
