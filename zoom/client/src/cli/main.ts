#!/usr/bin/env node
import fs from "node:fs";
import path from "node:path";
import type { EngineEvent } from "../protocol/Connection.ts";
import { ZoomError } from "../protocol/Errors.ts";
import { Session, type Role } from "../session/Session.ts";

const usage = `zoom: look into a running Lens program (or any program with an inspection server)

  zoom launch [--socket PATH] -- <program> [its options]   start a program held at its first frame; prints the socket
  zoom methods  [--socket PATH]                            what the program can do
  zoom describe [--socket PATH] <method>                   one method: its schema and examples
  zoom call     [--socket PATH] [--out DIR] <method> [params as JSON]
                                                           call a method; pictures and other data go to files in DIR
  zoom help

The socket is --socket PATH or the environment variable ZOOM_SOCKET. Every command attaches, does its work and leaves the program running.
Exit codes: 0 done, 1 the engine refused or the call failed (the error is printed on standard error), 2 wrong use.`;

class UsageError extends Error {}

function take(args: string[], flag: string): string | undefined {
  const at = args.indexOf(flag);
  if (at < 0) return undefined;
  const value = args[at + 1];
  if (value === undefined) throw new UsageError(`${flag} needs a value`);
  args.splice(at, 2);
  return value;
}

function socketOf(args: string[]): string {
  const socket = take(args, "--socket") ?? process.env["ZOOM_SOCKET"];
  if (!socket) throw new UsageError("which program? give --socket PATH, or set ZOOM_SOCKET (zoom launch prints the path)");
  return socket;
}

function show(value: unknown): void {
  process.stdout.write(JSON.stringify(value, null, 2) + "\n");
}

async function run(argv: string[]): Promise<number> {
  const [command, ...args] = argv;
  switch (command) {
    case undefined:
    case "help":
    case "--help":
    case "-h":
      process.stdout.write(usage + "\n");
      return command === undefined ? 2 : 0;

    case "launch": {
      const dash = args.indexOf("--");
      if (dash < 0 || args[dash + 1] === undefined) throw new UsageError("zoom launch needs the program after --");
      const own = args.slice(0, dash);
      const program = args.slice(dash + 1);
      const socket = take(own, "--socket");
      const session = await Session.launch({ command: program[0]!, args: program.slice(1), ...(socket ? { socket } : {}), detached: true });
      session.connection.close();
      process.stdout.write(`${session.socketPath}\n`);
      process.stderr.write(`started ${path.basename(program[0]!)} (pid ${session.pid}, ${session.catalog.engine.version}, ${session.catalog.engine.backend}), held at its first frame. Use it with: export ZOOM_SOCKET=${session.socketPath}\n`);
      return 0;
    }

    case "methods": {
      const session = await Session.attach(socketOf(args), "observer");
      for (const method of session.catalog.methods.values()) process.stdout.write(`${method.name.padEnd(28)} ${method.role.padEnd(11)} ${method.summary}\n`);
      session.connection.close();
      return 0;
    }

    case "describe": {
      const socket = socketOf(args);
      const name = args[0];
      if (!name) throw new UsageError("zoom describe needs a method name");
      const session = await Session.attach(socket, "observer");
      const method = session.catalog.methods.get(name);
      session.connection.close();
      if (!method) throw new UsageError(`there is no method ${name}`);
      show(method);
      return 0;
    }

    case "call": {
      const socket = socketOf(args);
      const out = take(args, "--out");
      const role = (take(args, "--role") ?? "controller") as Role;
      const [method, text] = args;
      if (!method) throw new UsageError("zoom call needs a method name");
      let params: Record<string, unknown> = {};
      if (text !== undefined) {
        try {
          params = JSON.parse(text) as Record<string, unknown>;
        } catch {
          throw new UsageError(`the params are not JSON: ${text}`);
        }
      }
      const session = await Session.attach(socket, role);
      session.connection.on("event", (event: EngineEvent) => process.stderr.write(`event ${JSON.stringify(event)}\n`));
      try {
        const reply = await session.call(method, params);
        const files: string[] = [];
        if (reply.blobs.length > 0) {
          const dir = out ?? ".";
          fs.mkdirSync(dir, { recursive: true });
          for (const blob of reply.blobs) {
            const extension = blob.mime.split("/")[1]?.split(";")[0] ?? "bin";
            const file = path.join(dir, `${method.replaceAll(".", "-")}-${Date.now()}-${blob.id}.${extension}`);
            fs.writeFileSync(file, Buffer.from(blob.data, "base64"));
            files.push(file);
          }
        }
        show(files.length > 0 ? { ...reply.result, files } : reply.result);
        return 0;
      } finally {
        session.connection.close();
      }
    }

    default:
      throw new UsageError(`unknown command ${command}`);
  }
}

try {
  process.exitCode = await run(process.argv.slice(2));
} catch (error) {
  if (error instanceof UsageError) {
    process.stderr.write(`zoom: ${error.message}\n\n${usage}\n`);
    process.exitCode = 2;
  } else if (error instanceof ZoomError) {
    process.stderr.write(JSON.stringify({ error: error.toJSON() }, null, 2) + "\n");
    process.exitCode = 1;
  } else {
    throw error;
  }
}
