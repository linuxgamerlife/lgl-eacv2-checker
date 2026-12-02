# Changelog

## 0.2.0-1 - 2026-12-02

- Require the `sysctl.kernel.kexec_load_disabled=1` boot option on the kernel
  command line, in addition to the runtime sysctl value, and replace the
  sysctl drop-in remediation with a `grubby` boot option update.
- Add an EAC boot options check for `lockdown=integrity`, `iommu.passthrough=0`,
  `intel_iommu=on` on Intel systems, and `sysctl.kernel.kexec_load_disabled=1`.

## 0.1.0-2 - 2026-11-15

- Add live updates for desktop theme, accent colour, user GTK CSS, imported CSS,
  dark status colours, and the desktop monospace font.

## 0.1.0-1 - 2026-11-15

- Add the initial GTK 4 application and read-only checking engine.
- Check Fedora identity, UEFI boot, kernel lockdown, kexec, IOMMU groups, and
  expected Linux Security Modules.
- Add evidence, plain language remediation, labelled copyable commands, and a
  startup beta warning.
- Add fixture-based core tests and a GTK lifecycle smoke test.
- Check that the running kernel is an unmodified Fedora `kernel-core` package.
- Add Fedora RPM and COPR packaging.
