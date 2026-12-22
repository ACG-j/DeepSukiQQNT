# DeepSuki QQNT protocol runtime and OneBot server.
# Third-party dependencies only; must never include product/ or private/ headers.

find_package(OpenSSL REQUIRED)
find_package(Trantor CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
find_package(c-ares CONFIG REQUIRED)
find_path(SILK_SDK_INCLUDE_DIR silk/SKP_Silk_SDK_API.h REQUIRED)
find_library(SILK_SDK_LIBRARY NAMES SKP_Silk_SDK REQUIRED)
add_library(SKP::SilkSDK STATIC IMPORTED)
set_target_properties(SKP::SilkSDK PROPERTIES
    IMPORTED_LOCATION "${SILK_SDK_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${SILK_SDK_INCLUDE_DIR}"
)

option(DEEPSUKI_QQNT_BUILD_TESTS "Build qqnt tests" ${DEEPSUKI_BUILD_TESTS})
option(DEEPSUKI_QQNT_BUILD_CATCH2 "Also build the Catch2 suite" ON)
option(DEEPSUKI_QQNT_BUILD_TOOLS "Build qqnt command line tools" ON)

add_library(deepsuki_qqnt STATIC
    src/device_identity.cpp
    src/crypto/hash.cpp
    src/crypto/tea.cpp
    src/crypto/secp192k1.cpp
    src/codec/wire.cpp
    src/codec/tlv.cpp
    src/codec/mini_proto.cpp
    src/codec/service_frame.cpp
    src/codec/sso.cpp
    src/net/http.cpp
    src/net/http_server.cpp
    src/net/websocket.cpp
    src/net/async_http.cpp
    src/net/backup_dns.cpp
    src/net/resource_loader.cpp
    src/highway/frame.cpp
    src/highway/upload_budget.cpp
    src/highway/uploader.cpp
    src/wtlogin/trans_emp.cpp
    src/wtlogin/login_reply.cpp
    src/wtlogin/nt_login.cpp
    src/wtlogin/nt_login_crypto.cpp
    src/wtlogin/qr_login_request.cpp
    src/wtlogin/request_envelope.cpp
    src/wtlogin/trans_emp_reply.cpp
    src/platform/profile.cpp
    src/sign/whitelist.cpp
    src/sign/whitelist_data_1.cpp
    src/sign/whitelist_data_2.cpp
    src/sign/whitelist_data_3.cpp
    src/sign/qsign_client.cpp
    src/sign/qsign_http.cpp
    src/sign/qsign_protocol.cpp
    src/msf/address_policy.cpp
    src/msf/msf_client.cpp
    src/msf/sso_transport.cpp
    src/msf/sso_transport_lifecycle.cpp
    src/msf/sso_transport_credentials.cpp
    src/msf/sso_transport_channels.cpp
    src/msf/sso_transport_requests.cpp
    src/msf/sso_frame_codec.cpp
    src/msf/sso_pending_requests.cpp
    src/session/session_secret.cpp
    src/session/session_import.cpp
    src/session/keystore_replace.cpp
    src/session/credential_store.cpp
    src/session/session_store.cpp
    src/session/keystore_file.cpp
    src/session/ticket_import.cpp
    src/session/qr_login_flow.cpp
    src/session/bot_session.cpp
    src/session/session_channel.cpp
    src/session/session_connection.cpp
    src/session/session_heartbeat.cpp
    src/session/session_lifecycle.cpp
    src/session/session_qr_login.cpp
    src/session/session_registration.cpp
    src/session/session_requests.cpp
    src/session/session_state.cpp
    src/session/session_transport.cpp
    src/protocol/system_services.cpp
    src/protocol/account_ext.cpp
    src/protocol/contact_services.cpp
    src/protocol/highway_session.cpp
    src/protocol/oidb.cpp
    src/protocol/group_operations.cpp
    src/protocol/social_ops.cpp
    src/protocol/message_codec.cpp
    src/protocol/rich_media.cpp
    src/protocol/wav_codec.cpp
    src/protocol/silk_codec.cpp
    src/protocol/ftn_url.cpp
    src/protocol/group_fs.cpp
    src/protocol/group_fs_ack.cpp
    src/protocol/long_msg.cpp
    src/protocol/qzone.cpp
    src/protocol/contact_friend_requests.cpp
    src/protocol/contact_group_directory.cpp
    src/protocol/contact_group_notifications.cpp
    src/protocol/contact_group_roster.cpp
    src/protocol/contact_stranger_profile.cpp
    src/protocol/file_highway_upload_ext.cpp
    src/protocol/group_at_all_quota.cpp
    src/protocol/group_fs_file_transfer.cpp
    src/protocol/group_fs_inventory.cpp
    src/protocol/offline_file_transfer.cpp
    src/protocol/message_actions.cpp
    src/protocol/message_common_elem.cpp
    src/protocol/message_elements.cpp
    src/protocol/message_group_notice.cpp
    src/protocol/message_history.cpp
    src/protocol/message_legacy_media.cpp
    src/protocol/message_push.cpp
    src/protocol/message_send.cpp
    src/protocol/rich_media_delivery.cpp
    src/protocol/rich_media_requests.cpp
    src/protocol/rich_media_responses.cpp
    src/management/config.cpp
    src/logging/event_log.cpp
    src/logging/console_logger.cpp
    src/runtime/sso_dispatch.cpp
    src/runtime/outbound_image.cpp
    src/runtime/forward_sources.cpp
    src/runtime/forward_images.cpp
    src/runtime/bot_client.cpp
    src/runtime/client_events.cpp
    src/runtime/contact_cache.cpp
    src/runtime/contact_directory.cpp
    src/runtime/group_actions.cpp
    src/runtime/media_access.cpp
    src/runtime/message_enrichment.cpp
    src/runtime/message_history.cpp
    src/runtime/message_id_store.cpp
    src/runtime/message_sender.cpp
    src/runtime/social_actions.cpp
    src/runtime/media_pipeline.cpp
    src/runtime/media_upload.cpp
    src/onebot11/message_payload.cpp
    src/onebot11/cq_segment_parser.cpp
    src/onebot11/cq_codec.cpp
    src/onebot11/forward_nodes.cpp
    src/onebot11/config.cpp
    src/onebot11/action_account.cpp
    src/onebot11/action_contacts.cpp
    src/onebot11/action_files.cpp
    src/onebot11/action_group.cpp
    src/onebot11/action_group_web.cpp
    src/onebot11/action_history.cpp
    src/onebot11/action_interactions.cpp
    src/onebot11/action_media.cpp
    src/onebot11/action_messages.cpp
    src/onebot11/action_params.cpp
    src/onebot11/action_ptt_trans.cpp
    src/onebot11/action_qzone.cpp
    src/onebot11/action_response.cpp
    src/onebot11/action_router.cpp
    src/onebot11/event_subscription.cpp
    src/onebot11/forward_server.cpp
    src/onebot11/meta_events.cpp
    src/onebot11/reverse_ws.cpp
    src/onebot11/webhook_sender.cpp
    src/onebot11/ws_actions.cpp
    src/onebot11/server.cpp
    src/milky/server.cpp
    src/milky/api_router.cpp
    src/milky/protocol_adapter.cpp
    src/native/qqnt_api.cpp
    src/native/qqnt_api_json.cpp
    src/native/qqnt_api_callbacks.cpp
    src/util/qr_code.cpp
    src/util/qr_codewords.cpp
    src/util/qr_matrix.cpp
    src/util/qr_render.cpp
)
add_library(DeepSuki::QQNT ALIAS deepsuki_qqnt)

target_sources(deepsuki_qqnt PUBLIC FILE_SET CXX_MODULES
    BASE_DIRS src include
    FILES src/qqnt.cppm
          include/deepsuki/qqnt/management/config.cppm
          include/deepsuki/qqnt/milky/server.cppm
          include/deepsuki/qqnt/msf/msf_options.cppm
          include/deepsuki/qqnt/msf/sso_transport.cppm
          include/deepsuki/qqnt/msf/sso_types.cppm
          include/deepsuki/qqnt/onebot11/config.cppm
          include/deepsuki/qqnt/onebot11/cq_codec.cppm
          include/deepsuki/qqnt/onebot11/server.cppm
          include/deepsuki/qqnt/runtime/bot_client.cppm
          include/deepsuki/qqnt/runtime/bot_client_callbacks.cppm
          include/deepsuki/qqnt/runtime/contact_cache.cppm
          include/deepsuki/qqnt/runtime/media_pipeline.cppm
          include/deepsuki/qqnt/runtime/message_id_store.cppm
          include/deepsuki/qqnt/runtime/outbound_types.cppm
          include/deepsuki/qqnt/session/bot_session.cppm
          include/deepsuki/qqnt/session/bot_session_types.cppm
          include/deepsuki/qqnt/session/credential_store.cppm
          include/deepsuki/qqnt/session/keystore_file.cppm
          include/deepsuki/qqnt/session/qr_login_flow.cppm
          include/deepsuki/qqnt/session/qr_login_state.cppm
          include/deepsuki/qqnt/session/session_identity.cppm
          include/deepsuki/qqnt/session/session_import.cppm
          include/deepsuki/qqnt/session/session_store.cppm
          include/deepsuki/qqnt/session/ticket_import.cppm
          include/deepsuki/qqnt/sign/qsign_client.cppm
          include/deepsuki/qqnt/sign/qsign_types.cppm
          include/deepsuki/qqnt/sign/whitelist.cppm
          include/deepsuki/qqnt/wtlogin/login_reply.cppm
          include/deepsuki/qqnt/wtlogin/nt_login.cppm
          include/deepsuki/qqnt/wtlogin/qr_attempt.cppm
          include/deepsuki/qqnt/wtlogin/trans_emp.cppm
          src/milky/api_router.cppm
          src/milky/protocol_adapter.cppm
          src/msf/sso_frame_codec.cppm
          src/msf/sso_pending_requests.cppm
          src/msf/sso_channel_manager.cppm
          src/msf/sso_credentials.cppm
          src/msf/sso_request_preparer.cppm
          src/onebot11/action_account.cppm
          src/onebot11/action_contacts.cppm
          src/onebot11/action_files.cppm
          src/onebot11/action_group.cppm
          src/onebot11/action_group_web.cppm
          src/onebot11/action_history.cppm
          src/onebot11/action_interactions.cppm
          src/onebot11/action_media.cppm
          src/onebot11/action_messages.cppm
          src/onebot11/action_params.cppm
          src/onebot11/action_ptt_trans.cppm
          src/onebot11/action_qzone.cppm
          src/onebot11/action_response.cppm
          src/onebot11/action_router.cppm
          src/onebot11/cq_segment_parser.cppm
          src/onebot11/event_subscription.cppm
          src/onebot11/forward_nodes.cppm
          src/onebot11/forward_server.cppm
          src/onebot11/message_payload.cppm
          src/onebot11/meta_events.cppm
          src/onebot11/reverse_ws.cppm
          src/onebot11/server_lifetime.cppm
          src/onebot11/webhook_sender.cppm
          src/onebot11/ws_actions.cppm
          src/runtime/client_events.cppm
          src/runtime/contact_directory.cppm
          src/runtime/forward_images.cppm
          src/runtime/forward_sources.cppm
          src/runtime/group_actions.cppm
          src/runtime/media_access.cppm
          src/runtime/media_upload.cppm
          src/runtime/message_enrichment.cppm
          src/runtime/message_history.cppm
          src/runtime/message_sender.cppm
          src/runtime/outbound_image.cppm
          src/runtime/social_actions.cppm
          src/runtime/sso_dispatch.cppm
          src/session/keystore_replace.cppm
          src/session/session_channel.cppm
          src/session/session_connection.cppm
          src/session/session_epoch.cppm
          src/session/session_heartbeat.cppm
          src/session/session_lifecycle.cppm
          src/session/session_qr_login.cppm
          src/session/session_registration.cppm
          src/session/session_requests.cppm
          src/session/session_secret.cppm
          src/session/session_state.cppm
          src/session/session_transport.cppm
          src/sign/qsign_http.cppm
          src/sign/qsign_protocol.cppm
          src/wtlogin/request_envelope.cppm
          src/wtlogin/sensitive_vector.cppm
          src/msf/address_policy.cppm
          src/highway/upload_budget.cppm
          include/deepsuki/qqnt/msf/msf_client.cppm
          include/deepsuki/qqnt/highway/uploader.cppm
          include/deepsuki/qqnt/highway/frame.cppm
          src/protocol/proto_fields.cppm
          src/protocol/contact_fs_oidb_reply.cppm
          src/protocol/ftn_url.cppm
          src/protocol/contact_profile_wire.cppm
          src/protocol/group_fs_ack.cppm
          src/protocol/group_fs_request_ids.cppm
          src/protocol/message_byte_strings.cppm
          src/protocol/message_common_message.cppm
          src/protocol/message_element_decode.cppm
          src/protocol/message_element_payloads.cppm
          src/protocol/message_group_notice.cppm
          src/protocol/message_picture_url.cppm
          include/deepsuki/qqnt/protocol/system_services.cppm
          include/deepsuki/qqnt/protocol/account_ext.cppm
          include/deepsuki/qqnt/protocol/social_ops.cppm
          include/deepsuki/qqnt/protocol/rich_media.cppm
          include/deepsuki/qqnt/protocol/audio_codec.cppm
          include/deepsuki/qqnt/protocol/qzone.cppm
          include/deepsuki/qqnt/protocol/oidb.cppm
          include/deepsuki/qqnt/protocol/contact_services.cppm
          include/deepsuki/qqnt/protocol/contact_types.cppm
          include/deepsuki/qqnt/protocol/group_at_all_quota.cppm
          include/deepsuki/qqnt/protocol/group_fs.cppm
          include/deepsuki/qqnt/protocol/long_msg.cppm
          include/deepsuki/qqnt/protocol/message_codec.cppm
          include/deepsuki/qqnt/protocol/message_types.cppm
          include/deepsuki/qqnt/protocol/push_events.cppm
          include/deepsuki/qqnt/protocol/highway_session.cppm
          include/deepsuki/qqnt/protocol/group_operations.cppm
          include/deepsuki/qqnt/net/http.cppm
          include/deepsuki/qqnt/net/http_server.cppm
          include/deepsuki/qqnt/net/websocket.cppm
          src/net/http_proxy.cppm
          src/net/http_response_reader.cppm
          include/deepsuki/qqnt/net/async_http.cppm
          src/net/backup_dns.cppm
          include/deepsuki/qqnt/net/resource_loader.cppm
          include/deepsuki/qqnt/crypto/hash.cppm
          include/deepsuki/qqnt/crypto/tea.cppm
          include/deepsuki/qqnt/crypto/secp192k1.cppm
          include/deepsuki/qqnt/codec/service_frame.cppm
          include/deepsuki/qqnt/codec/sso.cppm
          include/deepsuki/qqnt/device_identity.cppm
          include/deepsuki/qqnt/platform/profile.cppm
          include/deepsuki/qqnt/logging/event_log.cppm
          include/deepsuki/qqnt/logging/console_logger.cppm
          include/deepsuki/qqnt/util/qr_code.cppm
          src/util/saturating_u32.cppm
          include/deepsuki/qqnt/codec/mini_proto.cppm
          include/deepsuki/qqnt/codec/tlv.cppm
          include/deepsuki/qqnt/codec/wire.cppm)

target_compile_features(deepsuki_qqnt PUBLIC cxx_std_26)
target_include_directories(deepsuki_qqnt PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(deepsuki_qqnt PUBLIC
    OpenSSL::SSL
    OpenSSL::Crypto
    c-ares::cares
    Trantor::Trantor
    nlohmann_json::nlohmann_json
    ZLIB::ZLIB
)
target_link_libraries(deepsuki_qqnt PRIVATE SKP::SilkSDK)

if(MINGW)
    # Trantor 1.5.28 exports a Windows 7 baseline; QQNT targets Windows 10.
    get_target_property(trantor_defines Trantor::Trantor INTERFACE_COMPILE_DEFINITIONS)
    if("_WIN32_WINNT=0x0601" IN_LIST trantor_defines)
        list(REMOVE_ITEM trantor_defines "_WIN32_WINNT=0x0601")
        set_property(TARGET Trantor::Trantor PROPERTY INTERFACE_COMPILE_DEFINITIONS "${trantor_defines}")
    endif()
endif()
if(WIN32)
    target_link_libraries(deepsuki_qqnt PUBLIC ws2_32 PRIVATE advapi32)
    target_compile_definitions(deepsuki_qqnt PUBLIC
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        _WIN32_WINNT=0x0A00
    )
endif()
if(COMMAND deepsuki_apply_warnings)
    deepsuki_apply_warnings(deepsuki_qqnt)
endif()

# vcpkg ships dynamic DLLs; local runs and Catch test discovery need them
# next to the executables (exe dir is always first in the DLL search order).
function(deepsuki_qqnt_copy_runtime_dlls target)
    if(NOT WIN32)
        return()
    endif()
    # Trantor itself also imports libssl, even when the probe uses plain TCP.
    foreach(_dll libcrypto-3-x64.dll libssl-3-x64.dll trantor.dll z.dll cares.dll)
        set(_src "")
        foreach(_prefix IN LISTS CMAKE_PREFIX_PATH)
            foreach(_sub debug/bin bin)
                if(_src STREQUAL "" AND EXISTS "${_prefix}/${_sub}/${_dll}")
                    set(_src "${_prefix}/${_sub}/${_dll}")
                endif()
            endforeach()
        endforeach()
        if(NOT _src STREQUAL "")
            add_custom_command(TARGET ${target} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${_src}" "$<TARGET_FILE_DIR:${target}>")
        endif()
    endforeach()
endfunction()

if(DEEPSUKI_QQNT_BUILD_TOOLS)
    add_executable(qqnt_probe
        tools/qqnt_probe.cpp
        tools/probe/arguments.cpp
        tools/probe/frame_inspection.cpp
        tools/probe/heartbeat.cpp
        tools/probe/msf_link.cpp
        tools/probe/offline_checks.cpp
        tools/probe/qr_observation.cpp
        tools/probe/run_probe.cpp
        tools/probe/signing.cpp
    )
    target_link_libraries(qqnt_probe PRIVATE DeepSuki::QQNT)
    deepsuki_qqnt_copy_runtime_dlls(qqnt_probe)
    if(COMMAND deepsuki_apply_warnings)
        deepsuki_apply_warnings(qqnt_probe)
    endif()

    add_executable(qqnt_onebot
        tools/qqnt_onebot.cpp
        tools/onebot/arguments.cpp
        tools/onebot/config_file.cpp
        tools/onebot/console_events.cpp
        tools/onebot/management_listener.cpp
        tools/onebot/option_values.cpp
        tools/onebot/process_stop.cpp
        tools/onebot/qr_output.cpp
        tools/onebot/run_server.cpp
        tools/onebot/server_lifecycle.cpp
        tools/onebot/session_startup.cpp
    )
    target_link_libraries(qqnt_onebot PRIVATE DeepSuki::QQNT)
    deepsuki_qqnt_copy_runtime_dlls(qqnt_onebot)
    if(COMMAND deepsuki_apply_warnings)
        deepsuki_apply_warnings(qqnt_onebot)
    endif()
endif()

if(DEEPSUKI_QQNT_BUILD_TESTS)
    # Compile the consumer as C; link the runtime archive with the C++ driver.
    add_executable(qqnt_c_consumer tests/native_consumer.c)
    set_target_properties(qqnt_c_consumer PROPERTIES LINKER_LANGUAGE CXX)
    target_link_libraries(qqnt_c_consumer PRIVATE DeepSuki::QQNT)
    deepsuki_qqnt_copy_runtime_dlls(qqnt_c_consumer)
    add_test(NAME qqnt_c_consumer COMMAND qqnt_c_consumer)
    set_tests_properties(qqnt_c_consumer PROPERTIES TIMEOUT 15)

    if(DEEPSUKI_QQNT_BUILD_TOOLS)
        find_package(Python3 COMPONENTS Interpreter QUIET)
        if(Python3_Interpreter_FOUND)
            add_test(NAME qqnt_probe_integration
                COMMAND "${Python3_EXECUTABLE}"
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_probe_integration.py"
                    "$<TARGET_FILE:qqnt_probe>")
            set_tests_properties(qqnt_probe_integration PROPERTIES TIMEOUT 60)
            foreach(suite IN ITEMS config onebot_message)
                add_test(NAME qqnt_${suite}_integration
                    COMMAND "${Python3_EXECUTABLE}"
                        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_${suite}_integration.py"
                        "$<TARGET_FILE:qqnt_onebot>")
                set_tests_properties(qqnt_${suite}_integration PROPERTIES TIMEOUT 30)
            endforeach()
        endif()
    endif()
endif()

if(DEEPSUKI_QQNT_BUILD_TESTS AND DEEPSUKI_QQNT_BUILD_CATCH2)
    find_package(Catch2 3 CONFIG REQUIRED)
    add_executable(deepsuki_qqnt_tests
        tests/test_crypto.cpp
        tests/test_http_transport.cpp
        tests/test_http_boundaries.cpp
        tests/test_console_logger.cpp
        tests/test_codec_wire.cpp
        tests/test_codec_tlv.cpp
        tests/test_codec_mini_proto.cpp
        tests/test_codec_service.cpp
        tests/test_codec_sso.cpp
        tests/test_wire.cpp
        tests/test_mini_proto.cpp
        tests/test_tlv.cpp
        tests/test_credentials.cpp
        tests/test_device_identity.cpp
        tests/test_platform_profile.cpp
        tests/test_forward_nodes.cpp
        tests/test_extensions_milky_native.cpp
        tests/test_login_reply.cpp
        tests/test_contact_codecs.cpp
        tests/test_contacts_split.cpp
        tests/test_group_fs_split.cpp
        tests/test_message_bytes.cpp
        tests/test_rich_split.cpp
        tests/test_milky_split.cpp
        tests/test_qr_split.cpp
        tests/test_qr_code.cpp
        tests/test_msf_split.cpp
        tests/test_sign_split.cpp
        tests/test_session_split_lifecycle.cpp
        tests/test_trans_emp_split.cpp
        tests/test_message_codec.cpp
        tests/test_bot_client_actions.cpp
        tests/test_bot_client_cache.cpp
        tests/test_bot_client_lifetime.cpp
        tests/test_bot_client_messaging.cpp
        tests/test_cq_codec.cpp
        tests/test_onebot_actions.cpp
        tests/test_onebot_actions_ext.cpp
        tests/test_onebot_transport.cpp
        tests/test_onebot_reverse_ws.cpp
        tests/test_onebot_management.cpp
        tests/test_onebot_events.cpp
        tests/test_onebot11_server.cpp
        tests/test_onebot_config.cpp
        tests/test_qr_login_flow.cpp
        tests/test_backup_dns.cpp
        tests/test_session_event_log.cpp
        tests/test_session_protocol.cpp
        tests/test_session_lifecycle.cpp
        tests/test_session_reconnect.cpp
        tests/test_session_security_channel.cpp
        tests/test_session_lifecycle_fixture.cpp
        tests/test_session_mock_msf.cpp
        tests/test_session_mock_login.cpp
        tests/test_session_mock_qsign.cpp
        tests/test_session_mock_channel.cpp
        tests/test_sign.cpp
        tests/test_wtlogin.cpp
        tests/test_wtlogin_poll.cpp
        tests/test_wtlogin_exchange.cpp
        tests/test_long_msg.cpp
        tests/test_media_stack.cpp
        tests/test_audio_codec.cpp
        tests/test_resource_loader.cpp
        tests/test_highway.cpp
        tests/test_qzone.cpp
        tests/test_social_ops.cpp
        tests/test_modules.cpp
        tests/test_service_boundaries.cpp
    )
    target_link_libraries(deepsuki_qqnt_tests PRIVATE DeepSuki::QQNT Catch2::Catch2WithMain)
    target_include_directories(deepsuki_qqnt_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    deepsuki_qqnt_copy_runtime_dlls(deepsuki_qqnt_tests)
    if(COMMAND deepsuki_apply_warnings)
        deepsuki_apply_warnings(deepsuki_qqnt_tests)
    endif()
    include(Catch)
    # The hidden live cross-check consumes sensitive values through stdin and
    # is run only when explicitly selected, never by ordinary CTest discovery.
    catch_discover_tests(deepsuki_qqnt_tests TEST_SPEC "~[.]" PROPERTIES TIMEOUT 30)
endif()
