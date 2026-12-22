PinkMCP - PowerPC - private lab build

Copy PinkMCP to your local disk with both forks. If needed, expand PinkMCP.bin with StuffIt Expander. Never copy System Folder preferences from another Mac. This version does not use older MCP Identity files or unlock codes.

Check Date & Time and the time zone. For the first launch only, supply 256 bytes from a trusted cryptographic random source. For example, run openssl rand -hex 256 in a private terminal on a trusted computer. Paste the 512 hex digits into Set Up HTTPS and press Return. A successful paste clears the classic Mac clipboard. Keep that input secret and never reuse it. The server generates the keys on this Mac. Back up your files, but do not restore or clone the MCP TLS Server state.

In Edit > Preferences, export the public CA to the Desktop and verify its SHA-256 fingerprint on the client before trusting it. Use Show to read the token privately. Save changes with OK. Launch at startup is optional. It opens the app with sharing off.

Use https://pink-mac.home.arpa:19862/mcp and an Authorization header with Bearer, a space, and the token. Set that local DNS name to this Mac's current IP. Use the exported CA for this client. Keep certificate verification on. Only allow trusted devices on the same private subnet. Never forward port 19862.

Allow Control gives authenticated clients full control, including files and input. Sharing stays on until stopped or the address changes. Preferences > Stop Sharing pauses it. Stop & Quit exits. Request Log keeps the newest 128 entries in memory. See docs/pink-mac.md for full setup and recovery instructions.
