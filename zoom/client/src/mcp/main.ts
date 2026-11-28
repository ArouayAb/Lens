#!/usr/bin/env node
import { StdioServerTransport } from "@modelcontextprotocol/sdk/server/stdio.js";
import type { Role } from "../session/Session.ts";
import { ZoomMcpServer } from "./Server.ts";

// An MCP server on standard input and output, for a client such as Claude Code. Optionally attached to an engine from the start: `--attach SOCKET [--role observer]`.
const args = process.argv.slice(2);
const valueOf = (flag: string): string | undefined => {
  const at = args.indexOf(flag);
  return at >= 0 ? args[at + 1] : undefined;
};

const zoom = new ZoomMcpServer();
await zoom.server.connect(new StdioServerTransport());
const socket = valueOf("--attach") ?? process.env["ZOOM_SOCKET"];
if (socket) {
  try {
    await zoom.attach(socket, (valueOf("--role") as Role | undefined) ?? "controller");
  } catch (error) {
    process.stderr.write(`zoom: could not attach to ${socket}: ${(error as Error).message}\n`);
  }
}
const stop = async (): Promise<void> => {
  await zoom.shutdown();
  process.exit(0);
};
process.on("SIGINT", () => void stop());
process.on("SIGTERM", () => void stop());
process.stdin.on("end", () => void stop());
