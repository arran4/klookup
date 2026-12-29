// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

function stripHtml(html) {
    if (!html) return "";
    return html.replace(/<[^>]*>/g, "");
}

function search(query) {
    var url = "https://api.tvmaze.com/search/shows?q=" + encodeURIComponent(query);
    return host.fetch(url).then(function(resp) {
        if (!resp.ok) {
            throw new Error("TVMaze API error: HTTP " + resp.status);
        }
        return resp.json();
    }).then(mapSearch);
}

function mapSearch(data) {
        if (!Array.isArray(data)) {
            throw new Error("TVMaze returned an invalid search response");
        }
        var results = [];
        for (var i = 0; i < data.length; ++i) {
            var item = data[i];
            if (!item || !item.show) continue;
            var show = item.show;

            var fullSummary = stripHtml(show.summary || "");
            var desc = fullSummary.length > 200 ? fullSummary.substring(0, 200) + "..." : fullSummary;

            var additional = {
                language: show.language || "",
                premiered: show.premiered || "",
                status: show.status || ""
            };
            if (fullSummary) additional.full_summary = fullSummary;
            if (show.ended) additional.ended = String(show.ended);
            if (Number.isInteger(show.runtime) && show.runtime > 0) additional.runtime = show.runtime;
            if (Array.isArray(show.genres) && show.genres.length > 0) {
                additional.genres = show.genres.filter(function(g) { return typeof g === "string" && g.length; }).slice(0, 24);
            }
            if (show.network && typeof show.network.name === "string" && show.network.name) {
                additional.network = show.network.name;
            }
            if (show.schedule && Array.isArray(show.schedule.days) && show.schedule.days.length) {
                additional.schedule_days = show.schedule.days.filter(function(d) { return typeof d === "string" && d.length; });
            }
            if (show.schedule && typeof show.schedule.time === "string" && show.schedule.time) {
                additional.schedule_time = show.schedule.time;
            }
            if (typeof show.officialSite === "string" && /^https?:\/\//.test(show.officialSite)) {
                additional.official_site = show.officialSite;
            }
            if (show.image) {
                var poster = show.image.medium || show.image.original || "";
                if (typeof poster === "string" && /^https:\/\//.test(poster)) {
                    additional.cover_url = poster;
                }
            }
            if (show.rating && show.rating.average !== null && show.rating.average !== undefined) {
                additional.rating = Number(show.rating.average);
            }

            results.push({
                id: String(show.id),
                title: show.name || "",
                description: desc,
                url: show.url || "",
                type: "tvshow",
                additionalData: additional
            });
        }
        return results;
}

function getDetails(resultId) {
    var url = "https://api.tvmaze.com/shows/" + encodeURIComponent(resultId);
    return host.fetch(url).then(function(resp) {
        if (!resp.ok) {
            throw new Error("TVMaze show fetch error: HTTP " + resp.status);
        }
        return resp.json();
    }).then(function(show) {
        var values = [];
        if (show.genres && show.genres.length > 0) {
            values.push({ text: show.genres.join(", "), kind: "text" });
        }
        if (show.network && show.network.name) {
            values.push({ text: show.network.name, kind: "text" });
        }
        if (show.officialSite) {
            values.push({ text: "Official Website", url: show.officialSite, kind: "link" });
        }
        if (show.url) {
            values.push({ text: "TVMaze Page", url: show.url, kind: "link" });
        }

        var sections = [];
        if (values.length > 0) {
            sections.push({
                label: "Show Details",
                values: values
            });
        }

        var desc = stripHtml(show.summary || "");
        var markdown = "## " + (show.name || "Show") + "\n\n" + desc;
        var imgUrl = "";
        if (show.image) {
            imgUrl = show.image.medium || show.image.original || "";
        }
        if (imgUrl) {
            markdown = "![Poster](" + imgUrl + ")\n\n" + markdown;
        }

        var detailAdditional = {
            language: show.language || "",
            premiered: show.premiered || "",
            status: show.status || "",
            full_summary: desc
        };
        if (show.ended) detailAdditional.ended = String(show.ended);
        if (Number.isInteger(show.runtime) && show.runtime > 0) detailAdditional.runtime = show.runtime;
        if (Array.isArray(show.genres) && show.genres.length > 0) {
            detailAdditional.genres = show.genres.filter(function(g) { return typeof g === "string" && g.length; }).slice(0, 24);
        }
        if (show.network && show.network.name) detailAdditional.network = show.network.name;
        if (show.schedule && Array.isArray(show.schedule.days) && show.schedule.days.length) {
            detailAdditional.schedule_days = show.schedule.days;
        }
        if (show.schedule && show.schedule.time) detailAdditional.schedule_time = show.schedule.time;
        if (typeof show.officialSite === "string" && /^https?:\/\//.test(show.officialSite)) {
            detailAdditional.official_site = show.officialSite;
        }
        if (imgUrl && /^https:\/\//.test(imgUrl)) detailAdditional.cover_url = imgUrl;
        if (show.rating && show.rating.average !== null && show.rating.average !== undefined) {
            detailAdditional.rating = Number(show.rating.average);
        }

        return {
            result: {
                id: String(show.id),
                title: show.name || "",
                url: show.url || "",
                type: "tvshow",
                additionalData: detailAdditional
            },
            metadata: {
                attribution: ["TVMaze.com"],
                sections: sections
            },
            content: {
                format: "markdown",
                description: markdown
            }
        };
    });
}

function getPage(query, pageToken) {
    return search(query);
}

function getContent(resultId, contentToken) {
    return getDetails(resultId).then(function(details) {
        return {
            resultId: resultId,
            content: details.content,
            attribution: "TVMaze.com"
        };
    });
}

function selfTest(fixture) {
    if (!fixture || !Array.isArray(fixture.search)) throw new Error("Missing TVMaze diagnostic fixture");
    var rows = mapSearch(fixture.search);
    var rejected = false;
    try { mapSearch({error: "wrong shape"}); } catch (_) { rejected = true; }
    return {passed: rejected && mapSearch([]).length === 0 && rows.length === 1 && rows[0].id === "42" && rows[0].title === "Fixture 雪" && rows[0].additionalData.rating === 8};
}
module.exports = { search: search, getPage: getPage, getDetails: getDetails, getContent: getContent, selfTest: selfTest };
