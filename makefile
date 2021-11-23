include makefile.inc

NOW = $(shell date +"%Y-%m-%d(%H:%M:%S %z)")

# Extra destination directories
PKGDIR = ./output/$(MACHINE)/pkg/

# helper functions - used in multiple targets
define install_to
	$(INSTALL) -D -p -m 0644 odl/routing-manager-definition.odl $(1)/etc/amx/$(COMPONENT)/routing-manager-definition.odl
	$(INSTALL) -D -p -m 0644 odl/routing-manager-defaults.odl $(1)/etc/amx/$(COMPONENT)/routing-manager-defaults.odl
	$(INSTALL) -D -p -m 0755 odl/routing-manager.odl $(1)/etc/amx/$(COMPONENT)/routing-manager.odl
	$(INSTALL) -D -p -m 0660 acl/admin/$(COMPONENT).json $(1)$(ACLDIR)/admin/$(COMPONENT).json
	$(INSTALL) -d -m 0755 $(1)$(BINDIR)
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/$(COMPONENT).so $(1)/usr/lib/amx/$(COMPONENT)/$(COMPONENT).so
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/mod-routing-uci.so $(1)/usr/lib/amx/$(COMPONENT)/modules/mod-routing-uci.so
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/mod-routing-lin.so $(1)/usr/lib/amx/$(COMPONENT)/modules/mod-routing-lin.so
	$(INSTALL) -D -p -m 0755 scripts/$(COMPONENT).sh $(1)$(INITDIR)/$(COMPONENT)
endef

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
	$(MAKE) -C mod-routing-lin/src all
	$(MAKE) -C mod-routing-uci/src all

clean:
	$(MAKE) -C src clean
	$(MAKE) -C mod-routing-lin/src clean
	$(MAKE) -C mod-routing-uci/src clean
	$(MAKE) -C doc clean

install: all
	$(call install_to,$(DEST))
	ln -sfr $(DEST)/usr/bin/amxrt $(DEST)$(BINDIR)/$(COMPONENT)

package: all
	$(call install_to,$(PKGDIR))
	cd $(PKGDIR) && $(TAR) -czvf ../$(COMPONENT)-$(VERSION).tar.gz .
	cp $(PKGDIR)../$(COMPONENT)-$(VERSION).tar.gz .
	make -C packages

changelog:
	$(call create_changelog)

doc:
	$(MAKE) -C doc doc

	$(eval ODLFILES += odl/routing-manager-definition.odl)
	$(eval ODLFILES += odl/routing-manager-defaults.odl)
	$(eval ODLFILES += odl/routing-manager.odl)

	mkdir -p output/xml
	mkdir -p output/html
	amxo-cg -Gxml,output/xml/$(COMPONENT).xml $(or $(ODLFILES), "")
	amxo-xml-to -x html -o output-dir=output/html -o title="$(COMPONENT)" -o version=$(VERSION) -o sub-title="Datamodel reference" output/xml/*.xml

test:
	$(MAKE) -C test run
	$(MAKE) -C mod-routing-lin/test run
	$(MAKE) -C mod-routing-uci/test run
	$(MAKE) -C test coverage

.PHONY: all clean changelog install package doc test