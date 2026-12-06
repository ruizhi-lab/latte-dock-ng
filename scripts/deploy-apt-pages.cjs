// SPDX-License-Identifier: GPL-2.0-or-later
const timers = require("node:timers/promises");

const failedStatuses = new Set([
    "deployment_failed",
    "deployment_content_failed",
    "deployment_cancelled",
    "deployment_lost",
]);

module.exports = async function deployAptPages({ github, context, core, artifactId }) {
    if (!Number.isSafeInteger(artifactId) || artifactId <= 0) {
        throw new Error("GitHub Pages requires the artifact ID returned by the upload step.");
    }

    const { data: deployment } = await github.request("POST /repos/{owner}/{repo}/pages/deployments", {
        ...context.repo,
        artifact_id: artifactId,
        pages_build_version: context.sha,
        oidc_token: await core.getIDToken(),
    });
    // Some Pages responses provide the deployment identifier only in status_url.
    const deploymentId = deployment.id ?? deployment.status_url?.split("/").pop() ?? context.sha;
    core.info(`GitHub Pages accepted artifact ${artifactId} as deployment ${deploymentId}.`);

    const deadline = Date.now() + 600_000;
    while (Date.now() < deadline) {
        const { data } = await github.request("GET /repos/{owner}/{repo}/pages/deployments/{pages_deployment_id}", {
            ...context.repo,
            pages_deployment_id: deploymentId,
            request: { retries: 3, timeout: 15_000 },
        });
        if (data.status === "succeed") {
            core.setOutput("page_url", deployment.page_url);
            core.info(`GitHub Pages deployment ${deploymentId} succeeded.`);
            return;
        }
        if (failedStatuses.has(data.status)) {
            throw new Error(`GitHub Pages deployment ${deploymentId} returned ${data.status}.`);
        }
        await timers.setTimeout(10_000);
    }

    try {
        await github.request("POST /repos/{owner}/{repo}/pages/deployments/{pages_deployment_id}/cancel", {
            ...context.repo,
            pages_deployment_id: deploymentId,
        });
    } catch (error) {
        core.warning(`Could not cancel GitHub Pages deployment ${deploymentId}: ${error.message}`);
    }
    throw new Error(`GitHub Pages deployment ${deploymentId} did not finish in 10 minutes.`);
};
