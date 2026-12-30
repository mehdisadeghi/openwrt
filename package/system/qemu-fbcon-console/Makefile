#
# Copyright (C) 2026 Mehdi Sadeghi
#
# This is free software, licensed under the GNU General Public License v2.
# See /LICENSE for more information.
#

include $(TOPDIR)/rules.mk

PKG_NAME:=qemu-fbcon-console
PKG_VERSION:=1
PKG_RELEASE:=1

PKG_BUILD_DIR:=$(BUILD_DIR)/$(PKG_NAME)

PKG_MAINTAINER:=Mehdi Sadeghi <mehdi@mehdix.org>
PKG_LICENSE:=GPL-2.0-only

include $(INCLUDE_DIR)/package.mk

define Package/qemu-fbcon-console
  SECTION:=utils
  CATEGORY:=Utilities
  TITLE:=Fork-only QEMU framebuffer console shell
  DEPENDS:=base-files
endef

define Package/qemu-fbcon-console/description
  Fork-only (not for upstreaming, not in the real board profile):
  a preinit hook that appends "tty1::askfirst:/bin/sh" to /etc/inittab so
  QEMU users get an interactive shell on the virtio-gpu fbcon virtual
  terminal (switch to it with Ctrl-Alt-F2 / QEMU monitor sendkey).  The
  stock base-files inittab only has serial console entries; virtio-gpu is
  output-only otherwise.  The board profile does not install this package,
  so its inittab is unchanged.
endef

define Build/Compile
endef

define Package/qemu-fbcon-console/install
	$(INSTALL_DIR) $(1)/lib/preinit
	$(INSTALL_DATA) ./files/lib/preinit/85_qemu_fbcon_console $(1)/lib/preinit/
endef

$(eval $(call BuildPackage,qemu-fbcon-console))