import process from 'node:process';
import { createKicadApiServer } from './server.js';

const port = Number(process.env.KICAD_API_PORT ?? 4175);
const host = process.env.KICAD_API_HOST ?? '127.0.0.1';

const app = await createKicadApiServer({ logger: true });
await app.listen({ host, port });

