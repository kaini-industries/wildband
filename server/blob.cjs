'use strict';

const {get, put, BlobError, BlobPreconditionFailedError} = require('@vercel/blob');

function pathname(code) {
  if (typeof code !== 'string' || !/^[A-Z0-9]{8}$/.test(code)) return null;
  return `wildband/rooms/v1/${code}.json`;
}

// The SDK omits the If-Match header for an empty string. Fail closed so a
// missing ETag can never turn an update into an unconditional overwrite.
function requireEtag(etag) {
  if (typeof etag !== 'string' || !etag.trim() || etag.trim() === '*') {
    throw new Error('Expected a room ETag.');
  }
  return etag;
}

function createBlobStore() {
  async function read(code) {
    const path = pathname(code);
    if (!path) return null;
    const result = await get(path, {access:'private', useCache:false});
    if (!result) return null;
    const room = await new Response(result.stream).json();
    if (room?.code !== code) throw new Error('Stored room code mismatch.');
    return {room, etag:requireEtag(result.blob.etag)};
  }

  async function write(room, expectedEtag) {
    const path = pathname(room.code);
    if (!path) throw new Error('Invalid room code.');
    const create = expectedEtag === null;
    const condition = create ? {allowOverwrite:false} : {ifMatch:requireEtag(expectedEtag)};
    try {
      const result = await put(path, JSON.stringify(room), {
        access:'private', addRandomSuffix:false, contentType:'application/json',
        ttlDays:1, ...condition
      });
      return requireEtag(result.etag);
    } catch (error) {
      if (error instanceof BlobPreconditionFailedError) return null;
      // The SDK reports a duplicate create as a generic BlobError.
      if (create && error instanceof BlobError && /already exists/i.test(error.message)) return null;
      throw error;
    }
  }

  return {read, write};
}

module.exports = {createBlobStore};
