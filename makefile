include makefile.inc

NOW = $(shell date +"%Y-%m-%d(%H:%M:%S %z)")

# Extra destination directories
PKGDIR = ./output/$(MACHINE)/pkg/

define create_changelog
	@$(ECHO) "Update changelog"
	mv CHANGELOG.md CHANGELOG.md.bak
	head -n 9 CHANGELOG.md.bak > CHANGELOG.md
	$(ECHO) "" >> CHANGELOG.md
	$(ECHO) "## Release $(VERSION) - $(NOW)" >> CHANGELOG.md
	$(ECHO) "" >> CHANGELOG.md
	$(GIT) log --pretty=format:"- %s" $$($(GIT) describe --tags | grep -v "merge" | cut -d'-' -f1)..HEAD  >> CHANGELOG.md
	$(ECHO) "" >> CHANGELOG.md
	tail -n +10 CHANGELOG.md.bak >> CHANGELOG.md
	rm CHANGELOG.md.bak
endef

# targets
all:
	$(MAKE) -C src all
	$(MAKE) -C odl all
	$(MAKE) -C mod-routing-lin/src all
	$(MAKE) -C mod-routing-uci/src all

clean:
	$(MAKE) -C src clean
	$(MAKE) -C odl clean
	$(MAKE) -C mod-routing-lin/src clean
	$(MAKE) -C mod-routing-uci/src clean
	$(MAKE) -C doc clean

install: all
	$(INSTALL) -D -p -m 0644 odl/routing-manager-definition.odl $(DEST)/etc/amx/$(COMPONENT)/routing-manager-definition.odl
	$(INSTALL) -D -p -m 0644 odl/routing-manager_caps.odl $(DEST)/etc/amx/$(COMPONENT)/routing-manager_caps.odl
ifeq ($(CONFIG_GATEWAY),y)
	$(INSTALL) -D -p -m 0644 odl/routing-manager-defaults-gw.odl $(DEST)/etc/amx/$(COMPONENT)/routing-manager-defaults-gw.odl
endif
ifeq ($(CONFIG_ACCESSPOINT),y)
	$(INSTALL) -D -p -m 0644 odl/routing-manager-defaults-ap.odl $(DEST)/etc/amx/$(COMPONENT)/routing-manager-defaults-ap.odl
endif
ifeq ($(CONFIG_GATEWAY),y)
	$(INSTALL) -d -m 0755 $(DEST)/etc/amx/$(COMPONENT)
	ln -sfr $(DEST)/etc/amx/$(COMPONENT)/routing-manager-defaults-gw.odl $(DEST)/etc/amx/$(COMPONENT)/routing-manager-defaults.odl
endif
ifeq ($(CONFIG_ACCESSPOINT),y)
ifneq ($(CONFIG_GATEWAY),y)
	$(INSTALL) -d -m 0755 $(DEST)/etc/amx/$(COMPONENT)
	ln -sfr $(DEST)/etc/amx/$(COMPONENT)/routing-manager-defaults-ap.odl $(DEST)/etc/amx/$(COMPONENT)/routing-manager-defaults.odl
endif
endif
	$(INSTALL) -D -p -m 0755 odl/routing-manager.odl $(DEST)/etc/amx/$(COMPONENT)/routing-manager.odl
	$(INSTALL) -D -p -m 0660 acl/admin/$(COMPONENT).json $(DEST)$(ACLDIR)/admin/$(COMPONENT).json
	$(INSTALL) -D -p -m 0660 acl/cwmp/$(COMPONENT).json $(DEST)$(ACLDIR)/cwmp/$(COMPONENT).json
	$(INSTALL) -d -m 0755 $(DEST)$(BINDIR)
	ln -sfr $(DEST)/usr/bin/amxrt $(DEST)$(BINDIR)/$(COMPONENT)
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/$(COMPONENT).so $(DEST)/usr/lib/amx/$(COMPONENT)/$(COMPONENT).so
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/mod-routing-uci.so $(DEST)/usr/lib/amx/$(COMPONENT)/modules/mod-routing-uci.so
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/mod-routing-lin.so $(DEST)/usr/lib/amx/$(COMPONENT)/modules/mod-routing-lin.so
	$(INSTALL) -D -p -m 0755 scripts/$(COMPONENT).sh $(DEST)$(INITDIR)/$(COMPONENT)

package: all
	$(INSTALL) -D -p -m 0644 odl/routing-manager-definition.odl $(PKGDIR)/etc/amx/$(COMPONENT)/routing-manager-definition.odl
	$(INSTALL) -D -p -m 0644 odl/routing-manager_caps.odl $(PKGDIR)/etc/amx/$(COMPONENT)/routing-manager_caps.odl
ifeq ($(CONFIG_GATEWAY),y)
	$(INSTALL) -D -p -m 0644 odl/routing-manager-defaults-gw.odl $(PKGDIR)/etc/amx/$(COMPONENT)/routing-manager-defaults-gw.odl
endif
ifeq ($(CONFIG_ACCESSPOINT),y)
	$(INSTALL) -D -p -m 0644 odl/routing-manager-defaults-ap.odl $(PKGDIR)/etc/amx/$(COMPONENT)/routing-manager-defaults-ap.odl
endif
ifeq ($(CONFIG_GATEWAY),y)
	$(INSTALL) -d -m 0755 $(PKGDIR)/etc/amx/$(COMPONENT)
	rm -f $(PKGDIR)/etc/amx/$(COMPONENT)/routing-manager-defaults.odl
	ln -sfr $(PKGDIR)/etc/amx/$(COMPONENT)/routing-manager-defaults-gw.odl $(PKGDIR)/etc/amx/$(COMPONENT)/routing-manager-defaults.odl
endif
ifeq ($(CONFIG_ACCESSPOINT),y)
ifneq ($(CONFIG_GATEWAY),y)
	$(INSTALL) -d -m 0755 $(PKGDIR)/etc/amx/$(COMPONENT)
	rm -f $(PKGDIR)/etc/amx/$(COMPONENT)/routing-manager-defaults.odl
	ln -sfr $(PKGDIR)/etc/amx/$(COMPONENT)/routing-manager-defaults-ap.odl $(PKGDIR)/etc/amx/$(COMPONENT)/routing-manager-defaults.odl
endif
endif
	$(INSTALL) -D -p -m 0755 odl/routing-manager.odl $(PKGDIR)/etc/amx/$(COMPONENT)/routing-manager.odl
	$(INSTALL) -D -p -m 0660 acl/admin/$(COMPONENT).json $(PKGDIR)$(ACLDIR)/admin/$(COMPONENT).json
	$(INSTALL) -D -p -m 0660 acl/cwmp/$(COMPONENT).json $(PKGDIR)$(ACLDIR)/cwmp/$(COMPONENT).json
	$(INSTALL) -d -m 0755 $(PKGDIR)$(BINDIR)
	rm -f $(PKGDIR)$(BINDIR)/$(COMPONENT)
	ln -sfr $(PKGDIR)/usr/bin/amxrt $(PKGDIR)$(BINDIR)/$(COMPONENT)
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/$(COMPONENT).so $(PKGDIR)/usr/lib/amx/$(COMPONENT)/$(COMPONENT).so
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/mod-routing-uci.so $(PKGDIR)/usr/lib/amx/$(COMPONENT)/modules/mod-routing-uci.so
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/mod-routing-lin.so $(PKGDIR)/usr/lib/amx/$(COMPONENT)/modules/mod-routing-lin.so
	$(INSTALL) -D -p -m 0755 scripts/$(COMPONENT).sh $(PKGDIR)$(INITDIR)/$(COMPONENT)
	cd $(PKGDIR) && $(TAR) -czvf ../$(COMPONENT)-$(VERSION).tar.gz .
	cp $(PKGDIR)../$(COMPONENT)-$(VERSION).tar.gz .
	make -C packages

changelog:
	$(call create_changelog)

doc:
	$(MAKE) -C doc doc

	$(eval ODLFILES += odl/routing-manager-definition.odl)
	$(eval ODLFILES += odl/routing-manager_caps.odl)
ifeq ($(CONFIG_GATEWAY),y)
	$(eval ODLFILES += odl/routing-manager-defaults-gw.odl)
endif
ifeq ($(CONFIG_ACCESSPOINT),y)
	$(eval ODLFILES += odl/routing-manager-defaults-ap.odl)
endif
	$(eval ODLFILES += odl/routing-manager.odl)

	mkdir -p output/xml
	mkdir -p output/html
	mkdir -p output/confluence
	amxo-cg -Gxml,output/xml/$(COMPONENT).xml $(or $(ODLFILES), "")
	amxo-xml-to -x html -o output-dir=output/html -o title="$(COMPONENT)" -o version=$(VERSION) -o sub-title="Datamodel reference" output/xml/*.xml
	amxo-xml-to -x confluence -o output-dir=output/confluence -o title="$(COMPONENT)" -o version=$(VERSION) -o sub-title="Datamodel reference" output/xml/*.xml

test:
	$(MAKE) -C test run
	$(MAKE) -C mod-routing-lin/test run
	$(MAKE) -C mod-routing-uci/test run
	$(MAKE) -C test coverage

.PHONY: all clean changelog install package doc test