import fs from "node:fs";
import net from "node:net";
import os from "node:os";
import path from "node:path";

// A small engine that speaks the protocol, for the tests of the client: a socket that answers hello, describe and cancel and has a few methods of its own. It is the other end of what the client
// is tested against; the real engine is tested in tests/contract.
export interface FakeMethod {
  name: string;
  role: "observer" | "controller";
  summary: string;
  params: Record<string, unknown>;
  result: Record<string, unknown>;
  errors?: string[];
  // Runs the method. `reply` answers; `event` sends an event; `cancelled` says whether the client asked to cancel.
  run: (params: Record<string, unknown>, tools: { reply: (result: unknown, blobs?: unknown[]) => void; fail: (code: number, name: string, message: string, data?: unknown) => void; event: (params: Record<string, unknown>) => void; cancelled: () => boolean; alive: () => boolean }) => void;
}

const png = Buffer.from("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNkYPhfDwAChwGA60e6kgAAAABJRU5ErkJggg==", "base64");

export function defaultMethods(): FakeMethod[] {
  return [
    {
      name: "test.echo",
      role: "observer",
      summary: "Answers with its params.",
      params: { type: "object", properties: { text: { type: "string" } } },
      result: { type: "object" },
      run: (params, { reply }) => reply({ echo: params }),
    },
    {
      name: "test.step",
      role: "controller",
      summary: "Runs a number of frames, with progress, until done or cancelled.",
      params: { type: "object", required: ["frames"], properties: { frames: { type: "integer", minimum: 1 } } },
      result: { type: "object" },
      errors: ["cancelled"],
      run: (params, { reply, fail, event, cancelled, alive }) => {
        const total = Number(params["frames"]);
        let done = 0;
        const tick = setInterval(() => {
          if (!alive()) {
            clearInterval(tick);
            return;
          }
          if (cancelled()) {
            clearInterval(tick);
            fail(1008, "cancelled", `cancelled after ${done} frames`, { framesDone: done });
            return;
          }
          done += Math.max(1, Math.floor(total / 4));
          if (done >= total) {
            clearInterval(tick);
            reply({ frames: total, frame: String(total) });
          } else {
            event({ kind: "progress", framesDone: done, framesTotal: total });
          }
        }, 10);
      },
    },
    {
      name: "test.hang",
      role: "observer",
      summary: "Never answers (for timeouts and cancels).",
      params: { type: "object" },
      result: { type: "object" },
      run: (_params, { fail, cancelled, alive }) => {
        const wait = setInterval(() => {
          if (!alive()) {
            clearInterval(wait);
            return;
          }
          if (cancelled()) {
            clearInterval(wait);
            fail(1008, "cancelled", "cancelled", {});
          }
        }, 10);
      },
    },
    {
      name: "test.picture",
      role: "observer",
      summary: "Answers with a picture and some data.",
      params: { type: "object" },
      result: { type: "object" },
      run: (_params, { reply }) =>
        reply({ image: { blob: 0 } }, [
          { id: 0, mime: "image/png", encoding: "base64", size: png.length, data: png.toString("base64") },
          { id: 1, mime: "application/octet-stream", encoding: "base64", size: 3, data: Buffer.from([1, 2, 3]).toString("base64") },
        ]),
    },
    {
      name: "test.fail",
      role: "observer",
      summary: "Always refuses.",
      params: { type: "object" },
      result: { type: "object" },
      errors: ["bad_entity"],
      run: (_params, { fail }) => fail(1004, "bad_entity", "there is no such entity: pick one from the list", { entity: 9 }),
    },
  ];
}

export class FakeEngine {
  readonly socketPath: string;
  readonly received: { method: string; params: Record<string, unknown> }[] = [];
  private readonly server: net.Server;
  private readonly sockets = new Set<net.Socket>();
  private readonly methods: FakeMethod[];
  private eventSequence = 0;

  private constructor(socketPath: string, methods: FakeMethod[]) {
    this.socketPath = socketPath;
    this.methods = methods;
    this.server = net.createServer((socket) => this.accept(socket));
  }

  static async start(methods: FakeMethod[] = defaultMethods()): Promise<FakeEngine> {
    const dir = fs.mkdtempSync(path.join(os.tmpdir().startsWith("/var") ? "/tmp" : os.tmpdir(), "zoomt-"));
    const engine = new FakeEngine(path.join(dir, "s"), methods);
    await new Promise<void>((resolve) => engine.server.listen(engine.socketPath, resolve));
    return engine;
  }

  async close(): Promise<void> {
    for (const socket of this.sockets) socket.destroy();
    await new Promise<void>((resolve) => this.server.close(() => resolve()));
    fs.rmSync(path.dirname(this.socketPath), { recursive: true, force: true });
  }

  // Closes every client connection (the engine "goes away") and keeps listening.
  dropClients(): void {
    for (const socket of this.sockets) socket.destroy();
  }

  private accept(socket: net.Socket): void {
    this.sockets.add(socket);
    socket.setEncoding("utf8");
    socket.on("close", () => this.sockets.delete(socket));
    socket.on("error", () => undefined);
    const cancelled = new Set<number>();
    let buffer = "";
    socket.on("data", (chunk: string) => {
      buffer += chunk;
      for (;;) {
        const newline = buffer.indexOf("\n");
        if (newline < 0) return;
        const line = buffer.slice(0, newline);
        buffer = buffer.slice(newline + 1);
        if (line.trim() === "") continue;
        let message: { id: number; method: string; params?: Record<string, unknown> };
        try {
          message = JSON.parse(line) as typeof message;
        } catch {
          socket.write(JSON.stringify({ jsonrpc: "2.0", id: null, error: { code: -32700, name: "parse_error", message: "not JSON" } }) + "\n");
          continue;
        }
        this.handle(socket, message, cancelled);
      }
    });
  }

  private handle(socket: net.Socket, message: { id: number; method: string; params?: Record<string, unknown> }, cancelled: Set<number>): void {
    const params = message.params ?? {};
    this.received.push({ method: message.method, params });
    const send = (body: object): void => void socket.write(JSON.stringify({ jsonrpc: "2.0", id: message.id, ...body }) + "\n");
    const fail = (code: number, name: string, text: string, data?: unknown): void => send({ error: { code, name, message: text, ...(data === undefined ? {} : { data }) } });
    if (message.method === "hello") {
      send({
        result: {
          protocol: "1.0",
          connection: "1",
          engine: { version: "0.0-fake", backend: "null", gpu: "none", build: "test" },
          role: params["role"] === "observer" ? "observer" : "controller",
          capabilities: { blobs: ["base64"], modes: ["Armed"] },
          limits: { maxMessageBytes: 8388608 },
          methods: this.methods.map((method) => ({ name: method.name, since: "1.0", summary: method.summary, role: method.role })),
        },
      });
      return;
    }
    if (message.method === "describe") {
      const method = this.methods.find((m) => m.name === params["method"]);
      if (!method) return fail(-32601, "method_not_found", `there is no method ${String(params["method"])}`);
      send({ result: { name: method.name, since: "1.0", summary: method.summary, role: method.role, params: method.params, result: method.result, errors: method.errors ?? [], examples: [] } });
      return;
    }
    if (message.method === "cancel") {
      const target = params["id"] as number;
      cancelled.add(target);
      send({ result: { cancelled: true } });
      return;
    }
    const method = this.methods.find((m) => m.name === message.method);
    if (!method) return fail(-32601, "method_not_found", `there is no method ${message.method}`);
    method.run(params, {
      reply: (result, blobs) => send({ result, ...(blobs ? { blobs } : {}) }),
      fail,
      event: (eventParams) => void socket.write(JSON.stringify({ jsonrpc: "2.0", method: "event", params: { ...eventParams, seq: String(++this.eventSequence) } }) + "\n"),
      cancelled: () => cancelled.has(message.id),
      alive: () => !socket.destroyed,
    });
  }
}
