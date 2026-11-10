idf_component_register(
    SRCS "main.c"
        "../../release_proof.c" "../../sdk_event_release.c"
        "../../../np06/worker_contract.c"
        "../../../np03/http_worker.c"
        "../../../np02/executor_evidence.c"
        "../../../np01/transport_owner.c"
    INCLUDE_DIRS "." "../.." "../../../np06" "../../../np03" "../../../np02" "../../../np01"
    PRIV_REQUIRES esp_event
)
