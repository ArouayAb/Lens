// What went wrong, as the engine says it: a code, its name, a message that tells what to do, and machine-readable details. Also the failures that are the client's own (not connected, the engine went away).

export interface ErrorBody {
  code: number;
  name?: string;
  message: string;
  data?: unknown;
}

export class ZoomError extends Error {
  readonly code: number;
  readonly zoomName: string;
  readonly data: unknown;

  constructor(body: ErrorBody) {
    super(body.message);
    this.code = body.code;
    this.zoomName = body.name ?? "error";
    this.data = body.data;
  }

  toJSON(): ErrorBody {
    return { code: this.code, name: this.zoomName, message: this.message, ...(this.data === undefined ? {} : { data: this.data }) };
  }
}

// The client's own failures use codes below the engine's (JSON-RPC reserves -32000 to -32099 for the implementation).
export const clientCodes = { notConnected: -32001, disconnected: -32002, timeout: -32003, cannotLaunch: -32004, unknownMethod: -32005, badInput: -32006 } as const;

export function clientError(code: number, name: string, message: string, data?: unknown): ZoomError {
  return new ZoomError({ code, name, message, data });
}
