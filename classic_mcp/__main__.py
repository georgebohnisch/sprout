import argparse
import json
import sys
from pathlib import Path

from .server import create_server
from .wire import Fleet


def make_clients(directory: Path, config: Path):
    """Generate local client entries without changing any client or copying credentials."""

    def write(path, data):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(data, indent=2) + "\n")

    directory.mkdir(mode=0o700, parents=True, exist_ok=False)
    entry = {
        "command": sys.executable,
        "args": ["-I", "-m", "classic_mcp", "--config", str(config.resolve())],
    }
    write(directory / "claude.json", {"mcpServers": {"classic-mac": entry}})
    market = directory / "chatgpt"
    plugin = market / "plugins" / "classic-mac"
    schemas = "https://agent-plugins.org/schemas/1.0.0/"
    write(
        plugin / "plugin.json",
        {
            "$schema": schemas + "plugin.schema.json",
            "name": "classic-mac",
            "version": "0.1.0",
            "description": "Control a paired Mac OS 9 computer on your private network.",
        },
    )
    write(
        plugin / "mcp.json",
        {
            "$schema": schemas + "mcp.schema.json",
            "mcpServers": {"classic-mac": {"type": "stdio", **entry}},
        },
    )
    write(
        market / ".agents/plugins/marketplace.json",
        {
            "name": "classic-local",
            "plugins": [
                {
                    "name": "classic-mac",
                    "source": {"source": "local", "path": "./plugins/classic-mac"},
                    "policy": {"installation": "AVAILABLE", "authentication": "ON_INSTALL"},
                    "category": "Productivity",
                }
            ],
        },
    )


def main():
    parser = argparse.ArgumentParser(description="Classic Mac OS 9 MCP server (stdio)")
    parser.add_argument("--config", type=Path, required=True, help="Path to private targets.json")
    parser.add_argument(
        "--clients",
        type=Path,
        help="Write local Claude and ChatGPT setup files to a new directory and exit",
    )
    args = parser.parse_args()
    try:
        fleet = Fleet.load(args.config)
        if args.clients:
            make_clients(args.clients, args.config)
            return
    except (OSError, KeyError, TypeError, ValueError) as exc:
        parser.error(f"Check the Classic MCP configuration: {exc}")
    create_server(fleet).run(transport="stdio")


if __name__ == "__main__":
    main()
