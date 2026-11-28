import { EventEmitter } from "node:events";
import net from "node:net";
import { clientCodes, clientError, ZoomError, type ErrorBody } from "./Errors.ts";

export interface Blob {
  id: number;
  mime: string;
  encoding: string;
  size: number;
  data: string; // base64 in protocol 1.0
}

export interface Reply {
  result: Record<string, unknown>;
  blobs: Blob[];
}

// A notification of the engine: its number (a 64-bit value, as text), what kind it is, and the fields that kind has.
export interface EngineEvent {
  seq: string;
  kind: string;
  [field: string]: unknown;
}

export interface RequestOptions {
  // Aborting asks the engine to cancel the request (it still answers: with the result, or with `cancelled`).
  signal?: AbortSignal;
  // Gives up waiting after this long (the request is not cancelled: use a signal for that).
  timeoutMs?: number;
}

interface Pending {
  resolve: (reply: Reply) => void;
  reject: (error: ZoomError) => void;
  timer?: NodeJS.Timeout;
}

type Message = { id?: unknown; result?: unknown; error?: ErrorBody; blobs?: Blob[]; method?: string; params?: Record<string, unknown> };

// One conversation with an engine's inspection socket: JSON-RPC 2.0, one JSON object per line. It knows the shape of the protocol and nothing about any method: it sends a request and gives back its answer.
// Emits "event" (an EngineEvent) for the engine's notifications and "close" once when the connection ends.
export class Connection extends EventEmitter {
  private readonly socket: net.Socket;
  private buffer = "";
  private nextId = 1;
  private readonly pending = new Map<number, Pending>();
  private closed = false;

  private constructor(socket: net.Socket) {
    super();
    this.socket = socket;
    socket.setEncoding("utf8");
    socket.on("data", (chunk: string) => this.receive(chunk));
    socket.on("close", () => this.end());
    socket.on("error", () => this.end()); // the close that follows tells the callers
  }

  static connect(path: string, timeoutMs = 5000): Promise<Connection> {
    return new Promise((resolve, reject) => {
      const socket = net.createConnection({ path });
      const timer = setTimeout(() => {
        socket.destroy();
        reject(clientError(clientCodes.notConnected, "not_connected", `no answer from ${path} after ${timeoutMs} ms: is the program running with --inspect ${path}?`));
      }, timeoutMs);
      socket.once("connect", () => {
        clearTimeout(timer);
        resolve(new Connection(socket));
      });
      socket.once("error", (error: NodeJS.ErrnoException) => {
        clearTimeout(timer);
        const why = error.code === "ENOENT" ? "there is no such socket: start the program with --inspect and the same path" : error.code === "ECONNREFUSED" ? "nothing is listening there any more (a leftover socket file?)" : error.message;
        reject(clientError(clientCodes.notConnected, "not_connected", `cannot connect to ${path}: ${why}`));
      });
    });
  }

  get isOpen(): boolean {
    return !this.closed;
  }

  request(method: string, params: Record<string, unknown> = {}, options: RequestOptions = {}): Promise<Reply> {
    if (this.closed) return Promise.reject(clientError(clientCodes.disconnected, "disconnected", "the connection to the engine is closed"));
    const id = this.nextId++;
    return new Promise<Reply>((resolve, reject) => {
      const entry: Pending = { resolve, reject };
      if (options.timeoutMs !== undefined) {
        entry.timer = setTimeout(() => {
          this.pending.delete(id);
          reject(clientError(clientCodes.timeout, "timeout", `${method} was not answered within ${options.timeoutMs} ms (it may still be running in the engine)`));
        }, options.timeoutMs);
      }
      this.pending.set(id, entry);
      this.write({ jsonrpc: "2.0", id, method, params });
      const signal = options.signal;
      if (signal) {
        const cancel = () => void this.cancel(id);
        if (signal.aborted) cancel();
        else signal.addEventListener("abort", cancel, { once: true });
      }
    });
  }

  // Asks the engine to cancel a request of this connection. Its own answer arrives as that request's answer.
  private async cancel(id: number): Promise<void> {
    if (!this.pending.has(id) || this.closed) return;
    try {
      await this.request("cancel", { id });
    } catch {
      // the connection ended: the request fails with it
    }
  }

  close(): void {
    this.socket.destroy();
    this.end();
  }

  private write(message: object): void {
    this.socket.write(JSON.stringify(message) + "\n");
  }

  private receive(chunk: string): void {
    this.buffer += chunk;
    for (;;) {
      const newline = this.buffer.indexOf("\n");
      if (newline < 0) return;
      const line = this.buffer.slice(0, newline);
      this.buffer = this.buffer.slice(newline + 1);
      if (line.trim() !== "") this.handle(line);
    }
  }

  private handle(line: string): void {
    let message: Message;
    try {
      message = JSON.parse(line) as Message;
    } catch {
      return; // not a message of the protocol: nothing to answer
    }
    if (message.method === "event" && message.params) {
      this.emit("event", message.params as unknown as EngineEvent);
      return;
    }
    if (typeof message.id !== "number") return;
    const entry = this.pending.get(message.id);
    if (!entry) return;
    this.pending.delete(message.id);
    if (entry.timer) clearTimeout(entry.timer);
    if (message.error) entry.reject(new ZoomError(message.error));
    else entry.resolve({ result: (message.result ?? {}) as Record<string, unknown>, blobs: message.blobs ?? [] });
  }

  private end(): void {
    if (this.closed) return;
    this.closed = true;
    for (const entry of this.pending.values()) {
      if (entry.timer) clearTimeout(entry.timer);
      entry.reject(clientError(clientCodes.disconnected, "disconnected", "the engine closed the connection"));
    }
    this.pending.clear();
    this.emit("close");
  }
}
