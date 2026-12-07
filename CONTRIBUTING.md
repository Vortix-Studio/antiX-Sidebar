# Contributing to antiX Sidebar

Thank you for your interest in contributing to antiX Sidebar! Bug reports, documentation improvements, and code contributions are welcome.

- Project website: https://antix-sidebar.web.app
- Repository: https://github.com/Vortix-Studio/antiX-Sidebar

## Before you start

- Check existing issues and pull requests to see whether the topic is already being discussed.
- For major changes, open an issue first to discuss the proposed approach.
- Please follow the [Code of Conduct](CODE_OF_CONDUCT.md).

## Reporting bugs

When opening a bug report, include:

- A clear description of the problem
- Steps to reproduce it
- What you expected to happen
- Your antiX/Linux version and window manager
- Relevant logs or screenshots, after removing personal or sensitive information

## Suggesting a feature

Describe the problem the feature would solve, how you expect it to work, and any relevant examples or context.

## Development setup

antiX Sidebar is written in C++ and uses GTK3. On Debian or antiX, install the build dependencies with:

```bash
sudo apt install cmake pkg-config libgtk-3-dev libcairo2-dev \\
                 libcurl4-openssl-dev libxml2-dev libx11-dev
