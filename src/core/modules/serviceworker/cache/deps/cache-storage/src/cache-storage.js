const Cache = require('./cache');

class CacheStorage {
  /**
   * [delete description]
   * @return {[type]} [description]
   */
  async delete(cacheName) {
    // Resolves to false if there is nothing to delete
    return internal.cache_storage_delete(cacheName);
  }

  /**
   * [has description]
   * @return {Boolean} [description]
   */
  has(cacheName) {
    return this.keys().then((keys) => keys.includes(cacheName));
  }

  /**
   * resolves with an array containing strings corresponding to all of the named
   * Cache objects tracked by the CacheStorage.
   * Use this method to iterate over a list of all the Cache objects.
   *
   * @return <Promise>Array keyList
   */
  async keys() {
    /*
    const db = await openDB();

    // Start a new transaction
    const keys = db
      .transaction('storages', 'readonly')
      .objectStore('storages')
      .getAllKeys();

    return new Promise((rs) => (keys.onsuccess = () => rs(keys.result)));
    */
    return new Promise(async (resolve) => {
      let result = [];
      try {
        result = await internal.cache_storage_keys();
        resolve(result);
      } catch (e) {
        throw e;
      }
    });
  }

  /**
   * Checks if a given Request is a key in any of the Cache objects
   * that the CacheStorage object tracks and returns a Promise that
   * resolves to that match.
   *
   * @return Promise
   */
  async match(request, options) {
    let keys = await this.keys();

    for (let key of keys) {
      let cache = await this.open(key);
      let result = await cache.match(request, options);
      if (result) return result;
    }
  }

  /**
   * Resolves to the Cache object matching the cacheName
   * (a new cache is created if it doesn't exist.)
   *
   * @return {[type]} [description]
   */
  async open(cacheName) {
    if (arguments.length < 1) {
      throw new TypeError(
        `${arguments.length} argument required, but only ${arguments.length} present.`,
      );
    }
    const wrap = await internal.open(cacheName);
    return new Cache(cacheName, wrap);

    /*
    const db = await openDB()
    await new Promise((rs, rj) => {
      const tx = db.transaction('storages', 'readwrite')
      const store = tx.objectStore('storages')

      // Add some data
      store.put({ cacheName })

      tx.oncomplete = () => rs()
      tx.onerror = () => rj(tx.error)
    })

    return new Cache(cacheName)
    */
  }

  /**
   * [description]
   * @return {[type]} [description]
   */
  [Symbol.toStringTag]() {
    return 'CacheStorage';
  }
}

module.exports = {
  Cache,
  CacheStorage,
  caches: new CacheStorage(),
};
