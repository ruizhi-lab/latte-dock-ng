// SPDX-License-Identifier: GPL-2.0-or-later
const assert = require("node:assert/strict");
const timers = require("node:timers/promises");
const { test } = require("node:test");
const deploy = require("../scripts/deploy-apt-pages.cjs");

function fixture(statuses) {
    const requests = [];
    const outputs = {};
    const repo = { owner: "owner", repo: "latte-dock-ng" };
    const pageUrl = "https://owner.github.io/latte-dock-ng/";
    const options = {
        artifactId: 123,
        context: { repo, sha: "candidate" },
        core: {
            info() {},
            getIDToken: async () => "mock-oidc-token",
            setOutput: (name, value) => { outputs[name] = value; },
        },
        github: {
            async request(route, parameters) {
                requests.push({ route, parameters });
                if (route.endsWith("/cancel")) {
                    return {};
                }
                if (route.startsWith("POST ")) {
                    return { data: { status_url: "/pages/deployments/deployment-id", page_url: pageUrl } };
                }
                assert.ok(statuses.length, "unexpected deployment status request");
                return { data: { status: statuses.shift() } };
            },
        },
    };
    return { options, requests, outputs, repo, pageUrl };
}

test("deploys the exact uploaded artifact and waits for Pages success", async (t) => {
    t.mock.method(timers, "setTimeout", async () => {});
    const { options, requests, outputs, repo, pageUrl } = fixture(["deployment_queued", "succeed"]);
    await deploy(options);
    assert.deepEqual(requests[0], {
        route: "POST /repos/{owner}/{repo}/pages/deployments",
        parameters: {
            ...repo,
            artifact_id: 123,
            pages_build_version: "candidate",
            oidc_token: "mock-oidc-token",
        },
    });
    assert.equal(requests.length, 3);
    for (const { route, parameters } of requests.slice(1)) {
        assert.equal(route, "GET /repos/{owner}/{repo}/pages/deployments/{pages_deployment_id}");
        assert.equal(parameters.pages_deployment_id, "deployment-id");
    }
    assert.deepEqual(outputs, { page_url: pageUrl });
});

test("preserves the terminal deployment failure", async () => {
    const { options, requests, outputs } = fixture(["deployment_failed"]);
    await assert.rejects(deploy(options), /deployment-id returned deployment_failed/);
    assert.equal(requests.length, 2);
    assert.deepEqual(outputs, {});
});

test("rejects a missing upload ID before requesting a deployment", async () => {
    const { options, requests } = fixture([]);
    await assert.rejects(deploy({ ...options, artifactId: 0 }), /requires the artifact ID/);
    assert.equal(requests.length, 0);
});

test("cancels a deployment when the polling deadline expires", async (t) => {
    let now = 0;
    t.mock.method(Date, "now", () => now);
    t.mock.method(timers, "setTimeout", async () => { now = 600_000; });
    const { options, requests, outputs } = fixture(["deployment_in_progress"]);
    await assert.rejects(deploy(options), /did not finish in 10 minutes/);
    assert.equal(requests.length, 3);
    assert.equal(requests[2].route, "POST /repos/{owner}/{repo}/pages/deployments/{pages_deployment_id}/cancel");
    assert.equal(requests[2].parameters.pages_deployment_id, "deployment-id");
    assert.deepEqual(outputs, {});
});
