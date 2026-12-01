# How LockLights is maintained

[an1uk](https://github.com/an1uk) is the sole maintainer and repository administrator. The maintainer decides which changes to accept, handles private vulnerability reports, manages collaborator access and publishes releases. Contributors can propose changes through issues and pull requests. Record technical decisions and their reasons in the relevant issue or pull request.

## Review and release

Changes to `main` go through a pull request. The Windows build, CodeQL analysis and both fuzzing checks must pass on an up-to-date branch, and review conversations must be resolved. New high or critical CodeQL security findings and error-level findings block a merge. Independent reviews are welcome. Record an independent approval only when another person actually reviewed the change. [Active ruleset](https://github.com/an1uk/LockLights/rules/28479840)

The maintainer tags the accepted source. GitHub Actions builds the downloads and signs their provenance. The maintainer checks the release and manages the separate Store submission. [Release procedure](docs/publishing.md)

## Recovery and continuity

The owner grants repository access manually. Before adding a collaborator, confirm that they use multi-factor authentication and assign only the access their work requires. Remove access when the role ends.

The maintainer has confirmed that multi-factor authentication and a recovery method are in place. If the usual device is lost, use GitHub account recovery, review repository access and release history, revoke affected credentials and check the latest release against its attestation before publishing again. Store access is recovered separately through Partner Center.

There is no designated successor with release access. A prolonged absence can interrupt official releases. Contributors can rebuild tagged source and maintain a fork under the MIT licence. A successor publishing from a fork should identify the new repository and publisher so users can verify their downloads. Continuity of the original project within one week remains an open Silver criterion.
