TOOLS = \
    $(OUT)/lfsx \
    $(OUT)/yz2cli \
    $(OUT)/packcli \
    $(OUT)/udascli

$(OUT)/lfsx: tools/lfs/lfsx.c $(LIB)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $< -L$(OUT) -lhydrahazardfmt

$(OUT)/yz2cli: tools/yz2/yz2cli.c $(LIB)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $< -L$(OUT) -lhydrahazardfmt

$(OUT)/packcli: tools/pack/packcli.c $(LIB)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $< -L$(OUT) -lhydrahazardfmt

$(OUT)/udascli: tools/udas/udascli.c $(LIB)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $< -L$(OUT) -lhydrahazardfmt
