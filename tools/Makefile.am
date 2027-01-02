pysources = rpcfg.py rpcfgnui.py updinitcfg.py updwscfg.py krbparse.py \
updk5cfg.py disablessl.py geninitcfg.py buildinst.py unzipinst.sh rpcfgtui.py

testcfgfiles=testcfgs/mincfg.json \
testcfgs/sslcfg.json.in testcfgs/server.key testcfgs/server.crt cfg4ssl.sh

#gmssl test files
testcfgfiles +=  \
cfg4gmssl.sh updgmskey.py testcfgs/gmsslcfgs/signkey.pem \
testcfgs/gmsslcfgs/certs.pem testcfgs/gmsslcfgs/signcert.pem \
testcfgs/gmsslcfgs/clientkey.pem testcfgs/gmsslcfgs/clientcert.pem \
testcfgs/gmsslcfgs/initcfg.json.in

runtime_files= 

if ENABLE_GMSSL
#gmssl files
runtime_files += gmsslkey.sh
gmssl_cmd=install gmsslkey.sh $${BinDir}/rpcf/;
gmssl_prog="if [ -n \"$(DESTDIR)\" ]; then install /usr/local/bin/gmssl $${BinDir};fi;"
else
gmssl_cmd=true;
gmssl_prog=true;
endif

if ENABLE_OPENSSL
#openssl files
    runtime_files +=  opensslkey.sh testcfgs/openssl.cnf
    openssl_cmd=install opensslkey.sh $${BinDir}/rpcf/

    #installation information
    dist_testcfg_DATA=testcfgs/openssl.cnf
    testcfgdir=$(sysconfdir)/rpcf
else
    openssl_cmd=true;
endif

EXTRA_DIST= $(pysources) README.md README_cn.md runtest.sh.in regtest.sh \
ridlctst.sh updcfg.py.in Dockerfile.in Dockerfile.arm.in Dockerfile \
Dockerfile.arm buildall-deb.sh.in buildall-deb.sh buildall-fed.sh.in \
buildall-fed.sh makerpcf.sh  buildall-rasp.sh.in buildall-rasp.sh \
makerpcf-rasp.sh btinrtst.sh $(testcfgfiles) $(runtime_files) \
rpcfgtui-zh_CN.po CMakeLists.txt initws.sh fusetest.sh initkrb5.sh

locale_rpcfgtui_DATA=rpcfgtui.mo
locale_rpcfgtuidir=$(localedir)/zh_CN/LC_MESSAGES
rpcfgtui.mo: rpcfgtui-zh_CN.po
	msgfmt $< -o $@

docker:
	docker build -t rpcf .

install-exec-local:
	sed -e 's|[@]bindir[@]|${bindir}|g;s|[@]libdir[@]|${libdir}|g;s|[@]sysconfdir[@]|${sysconfdir}|g' runtest.sh.in > runtest.sh
	if [ "x$(DESTDIR)" == "x" ];then BinDir=$(bindir);\
	else BinDir=$(DESTDIR)$(bindir); fi;\
	if [ ! -e $${BinDir}/rpcf ]; then mkdir -p $${BinDir}/rpcf;fi; \
	install rpcfg.py updcfg.py rpcfgnui.py rpcfgtui.py updinitcfg.py updwscfg.py krbparse.py updk5cfg.py disablessl.py geninitcfg.py buildinst.py unzipinst.sh $${BinDir}/rpcf/;\
    chmod +x $${BinDir}/rpcf/{rpcfg,updcfg,rpcfgnui}.py;\
    eval $(gmssl_cmd) \
    eval $(gmssl_prog) \
    eval ${openssl_cmd}
    
uninstall-hook:
	if [ "x$(DESTDIR)" == "x" ];then BinDir=$(bindir); else BinDir=$(DESTDIR)$(bindir); fi;\
    pushd $${BinDir}/rpcf; rm ${pysources}; popd
