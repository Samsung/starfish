const requires = (i, args) => {
  if (args.length < i) {
    throw new TypeError(
      `${i} argument required, but only ${args.length} present.`,
    );
  }
};

const isReq = (req) => req && req instanceof Request;

const strip = (url, ignoreSearch) => {
  url = url.split('#')[0];
  return ignoreSearch ? url.split('?')[0] : url;
};

// The URLs of the entries that match, in the order they were added.
async function matchingURLs(wrap, request, options) {
  const { ignoreMethod, ignoreSearch } = options || {};
  if (request === undefined) return internal.cache_keys(wrap);
  request = isReq(request) ? request : new Request(request);
  if (request.method !== 'GET' && !ignoreMethod) return [];
  const url = strip(request.url, ignoreSearch);
  const urls = await internal.cache_keys(wrap);
  return urls.filter((entry) => strip(entry, ignoreSearch) === url);
}

const kWrap = Symbol('kWrap');

class Cache {
  constructor(cacheName, wrap) {
    this[kWrap] = wrap;
  }

  /**
   * Returns a Promise that resolves to the response associated
   * with the first matching request in the Cache object.
   *
   * @param  {[type]}  args [description]
   * @return {Promise}      [description]
   */
  async match(req, options) {
    requires(1, arguments);
    req = isReq(req) ? req : new Request(req);
    return (await this.matchAll(req, options))[0];
  }

  // Returns a Promise that resolves to an array
  // of all matching requests in the Cache object.
  async matchAll(req, options) {
    if (req === undefined || (options && options.ignoreSearch)) {
      const urls = await matchingURLs(this[kWrap], req, options);
      const found = urls.map((url) => internal.matchAll(this[kWrap], url));
      return (await Promise.all(found)).map((responses) => responses[0]);
    }
    if (isReq(req) && req.method !== 'GET' && !(options && options.ignoreMethod))
      return [];
    return internal.matchAll(this[kWrap], req);
  }

  // Takes a URL, retrieves it and adds the resulting response
  // object to the given cache. This is fuctionally equivalent
  // to calling fetch(), then using put() to add the results to the cache
  async add(request) {
    requires(1, arguments);
    return this.addAll([request]);
  }

  // Takes an array of URLs, retrieves them, and adds the
  // resulting response objects to the given cache.
  async addAll(requests) {
    requires(1, arguments);

    let results = [];

    for (let req of requests) {
      req = new Request(req);

      if (!/^((http|https):\/\/)/.test(req.url)) {
        throw new TypeError(
          `Add/AddAll does not support schemes other than "http" or "https"`,
        );
      }

      if (req.method !== 'GET') {
        throw new TypeError(`Add/AddAll only supports the GET request method`);
      }

      try {
        // FIXEME: fetch(req.clone()) doesn't work.
        // let res = await fetch(req.clone());
        // TODO: Use RequestInfo
        let res = await fetch(req);
        if (res.status === 206) {
          throw new TypeError(
            'Partial response (status code 206) is unsupported',
          );
        }
        if (!res.ok) {
          throw new TypeError('Request failed');
        }
        results.push([req, res]);
      } catch (e) {
        console.error(e);
        throw e;
      }
/*
       const clone = req.clone();

      await fetch(clone).then((res) => {
        if (res.status === 206) {
          throw new TypeError(
            'Partial response (status code 206) is unsupported',
          );
        }

        if (!res.ok) {
          throw new TypeError('Request failed');
        }

        results.push([req, res]);
      });
*/
    }
    await Promise.all(results.map((a) => this.put(...a)));
  }

  /**
   * Takes both a request and its response and adds it to the given cache.
   *
   * @param  {Request|String}  req  [description]
   * @param  {Response}        res  [description]
   * @return {Promise}              [description]
   */
  async put(req, res) {
    requires(2, arguments);

    req = isReq(req) ? req : new Request(req);

    // TODO: delete
    // await this.delete(req);

    if (!/^((http|https):\/\/)/.test(req.url)) {
      throw new TypeError(
        `Request scheme '${req.url.split(':')[0]}' is unsupported`,
      );
    }

    if (req.method !== 'GET') {
      throw new TypeError(`Request method '${req.method}' is unsupported`);
    }

    if (res.status === 206) {
      throw new TypeError('Partial response (status code 206) is unsupported');
    }

    let varyHeaders = res.headers.get('Vary');

    if (varyHeaders && varyHeaders.includes('*')) {
      throw new TypeError('Vary header contains *');
    }

    if (res.body != null && res.bodyUsed) {
      throw new TypeError('Response body is already used');
    }

    try {
      await internal.put(this[kWrap], req, res);
    } catch (e) {
      console.error(e);
      throw e;
    }
    /*
    let folder = wm(this);
    let cache = {
      cacheName: folder,
      headers: [...res.headers],
      status: res.status,
      statusText: res.statusText,
      body: await res.arrayBuffer(),
      reqUrl: req.url.replace(/#.*$/, ''),
      resUrl: res.url.replace(/#.*$/, ''),
      reqMethod: req.method,
    };

    const db = await openDB();

    await new Promise((rs, rj) => {
      const tx = db.transaction('caches', 'readwrite');
      const store = tx.objectStore('caches');

      // Add some data
      store.put(cache);

      tx.oncomplete = () => rs();
      tx.onerror = () => rj(tx.error);
    });
    */
  }

  // Finds the Cache entry whose key is the request, and if found,
  // deletes the Cache entry and returns a Promise that resolves to true.
  // If no Cache entry is found, it returns false.
  async delete(request, options) {
    requires(1, arguments);
    request = isReq(request) ? request : new Request(request);

    let deleted = false;
    for (const url of await matchingURLs(this[kWrap], request, options)) {
      if (await internal.cache_delete(this[kWrap], url)) deleted = true;
    }
    return deleted;
  }

  // Returns a Promise that resolves to an array of Cache keys.
  async keys(request, options) {
    const urls = await matchingURLs(this[kWrap], request, options);
    return urls.map((url) => new Request(url));
  }
}

module.exports = Cache;
