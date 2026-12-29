// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

var cache = Object.create(null);
var size = 10;
function mapBooks(data, offset) {
    if (!data || !Array.isArray(data.docs)) throw new Error("Open Library returned an invalid book response");
    var rows = data.docs.filter(function(book) {
        return book && typeof book.key === "string" && /^\/(?:works\/OL[0-9]+W|books\/OL[0-9]+M)$/.test(book.key) && typeof book.title === "string" && book.title.length;
    }).map(function(book) {
        var authors = Array.isArray(book.author_name) ? book.author_name.filter(function(name) { return typeof name === "string" && name.length; }) : [];
        var extra = {authors: authors, attribution: "Open Library / Internet Archive"};
        if (Number.isInteger(book.first_publish_year) && book.first_publish_year > 0) extra.first_publish_year = book.first_publish_year;
        if (Number.isInteger(book.edition_count) && book.edition_count > 0) extra.edition_count = book.edition_count;
        if (Array.isArray(book.publisher)) {
            var publishers = book.publisher.filter(function(p) { return typeof p === "string" && p.length; }).slice(0, 10);
            if (publishers.length) extra.publishers = publishers;
        }
        if (Array.isArray(book.language)) {
            var langs = book.language.filter(function(l) { return typeof l === "string" && l.length; }).slice(0, 12);
            if (langs.length) extra.languages = langs;
        }
        if (Array.isArray(book.isbn)) {
            var isbns = book.isbn.filter(function(i) { return typeof i === "string" && i.length; }).slice(0, 8);
            if (isbns.length) extra.isbns = isbns;
        }
        if (Array.isArray(book.subject)) {
            var subjects = book.subject.filter(function(s) { return typeof s === "string" && s.length; }).slice(0, 24);
            if (subjects.length) extra.subjects = subjects;
        }
        if (Number.isInteger(book.cover_i) && book.cover_i > 0) {
            extra.cover_url = "https://covers.openlibrary.org/b/id/" + book.cover_i + "-M.jpg";
        }
        return {id: book.key, title: book.title, description: authors.length ? "Author(s): " + authors.join(", ") : "Book record",
            url: "https://openlibrary.org" + book.key, type: "book", additionalData: extra};
    });
    var total = typeof data.numFound === "number" ? data.numFound : data.num_found;
    return {results: rows, nextToken: data.docs.length && Number.isFinite(total) && offset + size < total ? String(offset + size) : ""};
}
function fetchPage(query, offset) {
    if (typeof query !== "string" || !query.trim()) return {results: [], nextToken: ""};
    var key = JSON.stringify([query, offset]);
    if (cache[key] && Date.now() - cache[key].at < 60000) return cache[key].page;
    var url = "https://openlibrary.org/search.json?q=" + encodeURIComponent(query) + "&limit=10&offset=" + offset + "&fields=key,title,author_name,first_publish_year,edition_count,publisher,language,isbn,cover_i,subject";
    // The host shares spacing and Retry-After across engines, tabs and reloads.
    return host.fetch(url, {minimumIntervalMs: 1000, headers: {"User-Agent": "KLookup/0.1 (https://github.com/arran4/klookup)"}}).then(function(response) {
        if (response.status === 429) {
            var keys = Object.keys(response.headers || {}), seconds = 60;
            keys.forEach(function(key) { if (key.toLowerCase() === "retry-after") { var n = Number(response.headers[key]); if (isFinite(n) && n > 0) seconds = n; } });
            throw new Error("Open Library rate limited (HTTP 429); retry after " + Math.ceil(seconds) + " seconds");
        }
        if (!response.ok) throw new Error("Open Library API: HTTP " + response.status);
        return response.json();
    }).then(function(data) {
        var page = mapBooks(data, offset);
        if (Object.keys(cache).length >= 16) cache = Object.create(null);
        cache[key] = {at: Date.now(), page: page}; return page;
    });
}
function search(query) { return fetchPage(query, 0); }
function getPage(query, token) {
    if (token === "") return fetchPage(query, 0);
    if (!/^(?:0|[1-9][0-9]*)$/.test(token) || !Number.isSafeInteger(Number(token)) || Number(token) > Number.MAX_SAFE_INTEGER - size || Number(token) % size) throw new Error("Invalid Open Library page token");
    return fetchPage(query, Number(token));
}
function selfTest(fixture) {
    if (!fixture) throw new Error("Missing Open Library fixtures");
    var page = mapBooks(fixture.valid, 0), partial = mapBooks(fixture.partial, 0);
    var rejected = false; try { mapBooks(fixture.invalid, 0); } catch (_) { rejected = true; }
    return {passed: rejected && mapBooks(fixture.empty, 0).results.length === 0 && page.results.length === 1 && partial.results.length === 1 &&
        page.results[0].id === fixture.expected.id && page.results[0].title === fixture.expected.title && page.results[0].url === fixture.expected.url &&
        page.results[0].additionalData.first_publish_year === 1984 && page.results[0].additionalData.authors[0] === "Author 雪"};
}
module.exports = { search: search, getPage: getPage, selfTest: selfTest };
