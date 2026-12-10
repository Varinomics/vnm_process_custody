# Framework MSVC provisioning adaptation

Status: factual provenance record; permission and maintainer import approval remain unresolved. This record supplies neither assent nor a rights grant.

Material and repository paths:

- Destination: `.github/workflows/native-windows.yml`, the `Install required MSVC 14.51 component` step added in Custody commit `e0a8acf02fcd2536b5b17a8612b8c2d3f407b5bf` (workflow blob `97b9fdb370dc55dab0dd9009c4710fa16a904ecf`). The addition comprises 24 lines, including its step declaration and spacing.
- Scope: only the added Visual Studio/MSVC provisioning sequence. The shared-reader extraction and POSIX conflict reconciliation use Custody's existing material and are not this cross-repository adaptation.

Origin URL and exact upstream revision/release/publication:

- Repository: https://github.com/Varinomics/vnm_framework
- Verified source reference: [`.github/workflows/build-native.yml` at `8fc4104f8f64128d60738ed3840e25a2d8c28103`](https://github.com/Varinomics/vnm_framework/blob/8fc4104f8f64128d60738ed3840e25a2d8c28103/.github/workflows/build-native.yml), blob `b91bb42d6d0f21112d087fb8e59cdc280f25628f`; the Visual Studio installer lookup and versioned-component installation inside `Locate Visual Studio 2026 and install compiler cache`.
- The versioned-component provisioning was introduced in [`d7acd4e135001ae4303d03d9fd088a20954fc051`](https://github.com/Varinomics/vnm_framework/commit/d7acd4e135001ae4303d03d9fd088a20954fc051), dated 1 December 2026.
- These are verified source references. The original adaptation did not record its checkout revision, so this record does not claim that the author used precisely the inspected reference.

Authors/copyright holders and preserved notices:

- The introducing Framework commit and adapting Custody commit are attributed to GitHub account `imakris` (Ioannis Makris), also the author of Custody PR #6. No additional author was identified in the inspected provisioning addition.
- Framework's actual root licence states `Copyright © 2026 Varinomics Ltd.` The inspected workflow has no separate file-specific licence notice. The unchanged root licence text is reproduced below as provenance.
- A common contributor or copyright-holder name is not recorded here as evidence of authority or a separate permission.

Licence identifier/version and path to the actual licence text:

- No SPDX identifier or version is stated by this source licence. The actual text is [Framework `LICENSE` at the verified source reference](https://github.com/Varinomics/vnm_framework/blob/8fc4104f8f64128d60738ed3840e25a2d8c28103/LICENSE), blob `28483c9be1b8e5aa74da659306587ee70233a469`.
- The complete text is:

```text
Copyright © 2026 Varinomics Ltd.

No permission is granted to use, copy, modify, or distribute this software except under a separately executed written license agreement.
```

Import or adaptation description, including modifications:

- Adapt the existing installer path and `vswhere` lookup, Visual Studio `[18.0,19.0)` selection, MSVC `14.51.*` detection, versioned component installation, and exit-code handling (0 or 3010).
- Change the step name and the explanatory comments. Omit Framework's `RUNNER_ENVIRONMENT` self-hosted guard within Custody's fixed `windows-2025-vs2026` job.
- Do not copy Framework's later compiler-environment and compiler-cache initialization. Custody retains its existing initialization, verification, cache and test steps.

Permitted GPL distribution and combination:

- Not established. The inspected source licence supplies no permission without a separately executed written agreement. No applicable agreement or rights-holder authorization was available in the evidence reviewed. No permission for this route is asserted.

Permitted alternative distribution, or its precise exclusion/boundary:

- Not established, including distribution with Custody under its existing BSD-2-Clause terms. No separate written agreement or precise approved exclusion boundary has been established in the inspected evidence. No alternative-licensing permission is asserted.

Required notices, attribution and modification notices:

- Preserve the exact source copyright and licence facts above. The notices and other duties of any separate permission remain to be determined from that actual permission; this record does not invent them or certify that the current repository notices satisfy them.

Source/relink/installation obligations and the delivery route, if applicable:

- Unresolved pending actual rights review. The inspected licence does not itself specify a granted distribution route or its corresponding obligations. The fact that the adapted file is a CI workflow does not establish an exemption or permission.

Separate permissions or restrictions and evidence reference, if any:

- Restriction: the actual Framework licence quoted above. No separate permission or agreement reference has been established by the current review. If a valid confidential agreement is relied upon, an authorized reviewer must verify it and record only the appropriate opaque evidence reference here.

Maintainer, decision date and pull request:

- Maintainer decision: unresolved; no approval asserted.
- Decision date: unresolved.
- Pull request: https://github.com/Varinomics/vnm_process_custody/pull/6
- Factual source inspection: 10 December 2026. This inspection date is not a permission or approval date.
