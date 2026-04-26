SECTIONS
{
    .rodata.service_routes : {
        PROVIDE(__start_service_routes = .);
        KEEP(*(SORT(.rodata.service_routes)))
        PROVIDE(__stop_service_routes = .);
    }
}
INSERT AFTER .rodata;