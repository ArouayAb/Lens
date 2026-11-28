import { spawn, type ChildProcess } from "node:child_process";
import fs from "node:fs";
import { Connection, type Reply, type RequestOptions } from "../protocol/Connection.ts";
import { clientCodes, clientError } from "../protocol/Errors.ts";
import { loadCatalog, type Catalog } from "./Catalog.ts";
import { EventLog } from "./EventLog.ts";

export type Role = "observer" | "controller";

export interface LaunchOptions {
  command: string;
  args?: string[];
  cwd?: string;
  socket?: string; // where the program listens; by default a new file in /tmp
  role?: Role;
  // Detached: the program outlives this process (the command line); otherwise it is ours and ends with the session.
  detached?: boolean;
  startupMs?: number;
}

let launched = 0;

// A live conversation with one engine: the connection, what the engine said about itself, the events it sent, and (when this process started it) the program.
export class Session {
  readonly events = new EventLog();
  readonly socketPath: string;
  readonly connection: Connection;
  readonly catalog: Catalog;
  readonly pid: number | undefined; // of the program this process started (it may have been left running)
  private readonly child: ChildProcess | undefined;

  private constructor(socketPath: string, connection: Connection, catalog: Catalog, child?: ChildProcess, pid?: number) {
    this.socketPath = socketPath;
    this.connection = connection;
    this.catalog = catalog;
    this.child = child;
    this.pid = pid;
    connection.on("event", (event) => this.events.add(event));
  }

  static async attach(socketPath: string, role: Role = "controller"): Promise<Session> {
    const connection = await Connection.connect(socketPath);
    try {
      return new Session(socketPath, connection, await loadCatalog(connection, role));
    } catch (error) {
      connection.close();
      throw error;
    }
  }

  // Starts a program that has the engine's inspection server (it is given `--inspect <socket> --inspect-wait`, so it waits at its first frame), waits until it listens, and attaches.
  static async launch(options: LaunchOptions): Promise<Session> {
    const socket = options.socket ?? `/tmp/zoom-${process.pid}-${++launched}.sock`;
    const args = [...(options.args ?? []), "--inspect", socket, "--inspect-wait"];
    const child = spawn(options.command, args, { cwd: options.cwd, stdio: options.detached ? "ignore" : ["ignore", "pipe", "pipe"], detached: options.detached ?? false });
    let output = "";
    child.stdout?.on("data", (chunk: Buffer) => (output = (output + chunk.toString()).slice(-4000)));
    child.stderr?.on("data", (chunk: Buffer) => (output = (output + chunk.toString()).slice(-4000)));
    let exited: { code: number | null; signal: string | null } | undefined;
    let spawnFailure: Error | undefined;
    child.once("exit", (code, signal) => (exited = { code, signal }));
    child.once("error", (error) => (spawnFailure = error));

    const deadline = Date.now() + (options.startupMs ?? 30000);
    while (!fs.existsSync(socket)) {
      if (spawnFailure || exited || Date.now() > deadline) {
        const why = spawnFailure ? spawnFailure.message : exited ? `it ended with ${exited.signal ?? `code ${exited.code}`}` : "it did not start listening in time";
        child.kill("SIGKILL");
        throw clientError(clientCodes.cannotLaunch, "cannot_launch", `cannot launch ${options.command}: ${why}${output ? `\n${output.trim()}` : ""}`, { output });
      }
      await new Promise((resolve) => setTimeout(resolve, 25));
    }
    try {
      const connection = await Connection.connect(socket);
      const session = new Session(socket, connection, await loadCatalog(connection, options.role ?? "controller"), options.detached ? undefined : child, child.pid);
      if (options.detached) child.unref();
      return session;
    } catch (error) {
      child.kill("SIGKILL");
      throw error;
    }
  }

  get ownsProgram(): boolean {
    return this.child !== undefined;
  }

  async call(method: string, params: Record<string, unknown> = {}, options: RequestOptions = {}): Promise<Reply> {
    if (!this.catalog.methods.has(method)) {
      const names = [...this.catalog.methods.keys()];
      const close = names.filter((name) => name.split(".")[0] === method.split(".")[0]);
      throw clientError(clientCodes.unknownMethod, "unknown_method", `this engine has no method ${method}; ${close.length > 0 ? `similar: ${close.join(", ")}` : `it has: ${names.join(", ")}`}`, { methods: names });
    }
    return this.connection.request(method, params, options);
  }

  // Ends the conversation. A program this process started is ended too (asked politely, then killed); a program that was only attached to is left running.
  async close(): Promise<void> {
    this.connection.close();
    const child = this.child;
    if (child && child.exitCode === null && child.signalCode === null) {
      const gone = new Promise<void>((resolve) => child.once("exit", () => resolve()));
      child.kill("SIGTERM");
      const timer = setTimeout(() => child.kill("SIGKILL"), 2000);
      await gone;
      clearTimeout(timer);
    }
    if (this.child) fs.rmSync(this.socketPath, { force: true });
  }
}
