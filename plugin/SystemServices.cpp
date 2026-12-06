/*
* If not stated otherwise in this file or this component's LICENSE file the
* following copyright and licenses apply:
*
* Copyright 2026 RDK Management
*
* Licensed under the Apache License, Version 2.0 (the "License");
* you may not use this file except in compliance with the License.
* You may obtain a copy of the License at
*
* http://www.apache.org/licenses/LICENSE-2.0
*
* Unless required by applicable law or agreed to in writing, software
* distributed under the License is distributed on an "AS IS" BASIS,
* WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
* See the License for the specific language governing permissions and
* limitations under the License.
*/

#include "SystemServices.h"
#include "UtilsJsonRpc.h"
#include <interfaces/ISystemServices.h>

#define API_VERSION_NUMBER_MAJOR 1
#define API_VERSION_NUMBER_MINOR 0
#define API_VERSION_NUMBER_PATCH 0

// TODO: remove this
#define registerMethod(...) for (uint8_t i = 1; GetHandler(i); i++) GetHandler(i)->Register<JsonObject, JsonObject>(__VA_ARGS__)

namespace WPEFramework
{

    namespace {

        static Plugin::Metadata<Plugin::SystemServices> metadata(
            // Version (Major, Minor, Patch)
            API_VERSION_NUMBER_MAJOR, API_VERSION_NUMBER_MINOR, API_VERSION_NUMBER_PATCH,
            // Preconditions
            {},
            // Terminations
            {},
            // Controls
            {}
        );
    }

    namespace Plugin
    {

    /*
     *Register SystemServices module as wpeframework plugin
     **/
    SERVICE_REGISTRATION(SystemServices, API_VERSION_NUMBER_MAJOR, API_VERSION_NUMBER_MINOR, API_VERSION_NUMBER_PATCH);

    SystemServices::SystemServices() : _service(nullptr), _connectionId(0), _systemServices(nullptr), _systemServicesNotification(this)
    {
        SYSLOG(Logging::Startup, (_T("Systemservices Constructor")));
    }

    SystemServices::~SystemServices()
    {
        SYSLOG(Logging::Shutdown, (string(_T("SystemServices Destructor"))));
    }

    const string SystemServices::Initialize(PluginHost::IShell* service)
    {
        string message="";

        ASSERT(nullptr != service);
        ASSERT(nullptr == _service);
        ASSERT(nullptr == _systemServices);
        ASSERT(0 == _connectionId);

        SYSLOG(Logging::Startup, (_T("SystemServices::Initialize: PID=%u"), getpid()));

        _service = service;
        _service->AddRef();
        _service->Register(&_systemServicesNotification);
        CreateHandler({ 2 });
        _systemServices = _service->Root<Exchange::ISystemServices>(_connectionId, 5000, _T("SystemServicesImplementation"));

        if(nullptr != _systemServices)
        {
            _configure = _systemServices->QueryInterface<Exchange::IConfiguration>();
            if (_configure != nullptr)
            {
                uint32_t result = _configure->Configure(_service);
                if(result != Core::ERROR_NONE)
                {
                    message = _T("SystemServices could not be configured");
                }
            }
            else
            {
                message = _T("SystemServices implementation did not provide a configuration interface");
            }
            // Register for notifications
            _systemServices->Register(&_systemServicesNotification);
            // Invoking Plugin API register to wpeframework
            Exchange::JSystemServices::Register(*this, _systemServices);
            GetHandler(2)->Register<JsonObject, JsonObject>("getDeviceInfo", &SystemServices::getDeviceInfo_v2, this);
            GetHandler(2)->Register<JsonObject, JsonObject>("setMode", &SystemServices::SetMode_v2, this);
            GetHandler(2)->Register<JsonObject, JsonObject>("getSystemVersions", &SystemServices::getSystemVersions_v2, this);
            GetHandler(2)->Register<JsonObject, JsonObject>("requestSystemUptime", &SystemServices::requestSystemUptime_v2, this);
            GetHandler(2)->Register<JsonObject, JsonObject>("getFirmwareUpdateState", &SystemServices::getFirmwareUpdateState_v2, this);
            GetHandler(2)->Register<JsonObject, JsonObject>("getDownloadedFirmwareInfo", &SystemServices::getDownloadedFirmwareInfo_v2, this);
            GetHandler(2)->Register<JsonObject, JsonObject>("getSerialNumber", &SystemServices::getSerialNumber_v2, this);
            GetHandler(2)->Register<JsonObject, JsonObject>("getFirmwareUpdateInfo", &SystemServices::getFirmwareUpdateInfo_v2, this);
            GetHandler(2)->Register<JsonObject, JsonObject>("setPowerState", &SystemServices::setPowerState_v2, this);
            GetHandler(2)->Register<JsonObject, JsonObject>("uploadLogsAsync", &SystemServices::uploadLogsAsync_v2, this);

        }
        else
        {
            SYSLOG(Logging::Startup, (_T("SystemServices::Initialize: Failed to initialise SystemServices plugin")));
            message = _T("SystemServices plugin could not be initialised");
        }

        return message;
    }

    void SystemServices::Deinitialize(PluginHost::IShell* service)
    {
        ASSERT(_service == service);

        SYSLOG(Logging::Shutdown, (string(_T("SystemServices::Deinitialize"))));

        // Make sure the Activated and Deactivated are no longer called before we start cleaning up..
        _service->Unregister(&_systemServicesNotification);

        if (nullptr != _systemServices)
        {
            _systemServices->Unregister(&_systemServicesNotification);
            Exchange::JSystemServices::Unregister(*this);

            if (_configure != nullptr) {
                _configure->Release();
                _configure = nullptr;
            }

            // Stop processing:
            RPC::IRemoteConnection* connection = service->RemoteConnection(_connectionId);
            VARIABLE_IS_NOT_USED uint32_t result = _systemServices->Release();

            _systemServices = nullptr;

            // It should have been the last reference we are releasing,
            // so it should endup in a DESTRUCTION_SUCCEEDED, if not we
            // are leaking...
            ASSERT(result == Core::ERROR_DESTRUCTION_SUCCEEDED);

            // If this was running in a (container) process...
            if (nullptr != connection)
            {
               // Lets trigger the cleanup sequence for
               // out-of-process code. Which will guard
               // that unwilling processes, get shot if
               // not stopped friendly :-)
               try
               {
                   connection->Terminate();
                   // Log success if needed
                   LOGWARN("Connection terminated successfully.");
               }
               catch (const std::exception& e)
               {
                   std::string errorMessage = "Failed to terminate connection: ";
                   errorMessage += e.what();
                   LOGWARN("%s",errorMessage.c_str());
               }

               connection->Release();
            }
        }

        _connectionId = 0;
        _service->Release();
        _service = nullptr;
        SYSLOG(Logging::Shutdown, (string(_T("SystemServices de-initialised"))));
    }

    string SystemServices::Information() const
    {
       return "The SystemServices plugin is used to manage various system-level features.";
    }

    void SystemServices::Deactivated(RPC::IRemoteConnection* connection)
    {
        if (connection->Id() == _connectionId) {
            ASSERT(nullptr != _service);
            Core::IWorkerPool::Instance().Submit(PluginHost::IShell::Job::Create(_service, PluginHost::IShell::DEACTIVATED, PluginHost::IShell::FAILURE));
        }
    }

    uint32_t SystemServices::getDeviceInfo_v2(const JsonObject& parameters, JsonObject& response)
    {
        LOGINFO("getDeviceInfo_v2 - start");
        JsonArray paramsArr = parameters["params"].Array();
        // auto index(paramsArr.Elements());

        // while (index.Next() == true) {
        //     auto Ele = index.Current().String();
        //     LOGINFO("Ele = %s", Ele.c_str());
        // }

        std::vector<string> list;
        list.reserve(paramsArr.Length());
        auto iterator = paramsArr.Elements();
        while (iterator.Next() == true) {
            list.push_back(iterator.Current().Value());
        }

        // using paramIterImpl = RPC::IteratorType<RPC::IStringIterator, std::vector<string>>;
        // languages = Core::ServiceType<LangIterImpl>::Create<RPC::IStringIterator>(std::move(list));
        using paramIterImpl = RPC::IteratorType<RPC::IStringIterator>;
        RPC::IStringIterator* Iparams =
            Core::ServiceType<paramIterImpl>::Create<RPC::IStringIterator>(list);

        WPEFramework::Exchange::ISystemServices::DeviceInfo deviceInfo{};
        deviceInfo.success = false;
        _systemServices->GetDeviceInfo(Iparams, deviceInfo);
        Iparams->Release();

        //Print all elements in deviceInfo
        LOGINFO("deviceInfo.make = %s", deviceInfo.make.c_str());
        LOGINFO("deviceInfo.bluetoothMac = %s", deviceInfo.bluetoothMac.c_str());
        LOGINFO("deviceInfo.boxIP = %s", deviceInfo.boxIP.c_str());
        LOGINFO("deviceInfo.buildType = %s", deviceInfo.buildType.c_str());
        LOGINFO("deviceInfo.deviceType = %s", deviceInfo.deviceType.c_str());
        LOGINFO("deviceInfo.estbMac = %s", deviceInfo.estbMac.c_str());
        LOGINFO("deviceInfo.ethMac = %s", deviceInfo.ethMac.c_str());
        LOGINFO("deviceInfo.friendlyId = %s", deviceInfo.friendlyId.c_str());
        LOGINFO("deviceInfo.imageVersion = %s", deviceInfo.imageVersion.c_str());
        LOGINFO("deviceInfo.version = %s", deviceInfo.version.c_str());
        LOGINFO("deviceInfo.softwareVersion = %s", deviceInfo.softwareVersion.c_str());
        LOGINFO("deviceInfo.modelNumber = %s", deviceInfo.modelNumber.c_str());
        LOGINFO("deviceInfo.wifiMac = %s", deviceInfo.wifiMac.c_str());
        LOGINFO("deviceInfo.modelName = %s", deviceInfo.modelName.c_str());
        LOGINFO("deviceInfo.hardwareID = %s", deviceInfo.hardwareID.c_str());
        LOGINFO("deviceInfo.message = %s", deviceInfo.message.c_str());
        LOGINFO("deviceInfo.success = %s", deviceInfo.success ? "true" : "false");

        const auto addField = [&response](const char* key, const string& value) {
            if (!value.empty()) {
                response[key] = value;
            }
        };

        addField("make", deviceInfo.make);
        addField("bluetooth_mac", deviceInfo.bluetoothMac);
        addField("boxIP", deviceInfo.boxIP);
        addField("build_type", deviceInfo.buildType);
        addField("device_type", deviceInfo.deviceType);
        addField("estb_mac", deviceInfo.estbMac);
        addField("eth_mac", deviceInfo.ethMac);
        addField("friendly_id", deviceInfo.friendlyId);
        addField("imageVersion", deviceInfo.imageVersion);
        addField("version", deviceInfo.version);
        addField("software_version", deviceInfo.softwareVersion);
        addField("model_number", deviceInfo.modelNumber);
        addField("wifi_mac", deviceInfo.wifiMac);
        addField("modelName", deviceInfo.modelName);
        addField("hardwareID", deviceInfo.hardwareID);
        addField("message", deviceInfo.message);
        response["success"] = deviceInfo.success;

        LOGINFO("getDeviceInfo_v2 - end");
        returnResponse(deviceInfo.success);
    }

    uint32_t SystemServices::SetMode_v2(const JsonObject& parameters, JsonObject& response)
    {
        LOGINFO("SetMode_v2 - start");

        WPEFramework::Exchange::ISystemServices::ModeInfo modeInfo{};
        if (parameters.HasLabel("modeInfo")) {
            JsonObject modeInfoJson = parameters["modeInfo"].Object();
            modeInfo.mode = modeInfoJson.HasLabel("mode") ? modeInfoJson["mode"].String() : "";
            modeInfo.duration = modeInfoJson.HasLabel("duration") ? modeInfoJson["duration"].Number() : 0;
        } else {
            modeInfo.mode = parameters.HasLabel("mode") ? parameters["mode"].String() : "";
            modeInfo.duration = parameters.HasLabel("duration") ? parameters["duration"].Number() : 0;
        }

        uint32_t SysSrv_Status = 0;
        string errorMessage;
        bool success = false;

        _systemServices->SetMode(modeInfo, SysSrv_Status, errorMessage, success);

        if (!errorMessage.empty()) {
            response["message"] = errorMessage;
        }
        response["success"] = success;
        response["SysSrv_Status"] = static_cast<int>(SysSrv_Status);

        LOGINFO("SetMode_v2 - mode: %s, duration: %d, success: %s, SysSrv_Status: %u",
                modeInfo.mode.c_str(), modeInfo.duration,
                success ? "true" : "false", SysSrv_Status);
        LOGINFO("SetMode_v2 - end");
        returnResponse(success);
    }

    uint32_t SystemServices::getSystemVersions_v2(const JsonObject& parameters, JsonObject& response)
    {
        LOGINFO("getSystemVersions_v2 - start");

        WPEFramework::Exchange::ISystemServices::SystemVersionsInfo systemVersionsInfo{};
        systemVersionsInfo.success = false;
        _systemServices->GetSystemVersions(systemVersionsInfo);

        const auto addField = [&response](const char* key, const string& value) {
            if (!value.empty()) {
                response[key] = value;
            }
        };

        addField("stbVersion", systemVersionsInfo.stbVersion);
        addField("receiverVersion", systemVersionsInfo.receiverVersion);
        addField("stbTimestamp", systemVersionsInfo.stbTimestamp);
        response["success"] = systemVersionsInfo.success;

        LOGINFO("getSystemVersions_v2 - stbVersion: %s, receiverVersion: %s, stbTimestamp: %s, success: %s",
                systemVersionsInfo.stbVersion.c_str(), systemVersionsInfo.receiverVersion.c_str(),
                systemVersionsInfo.stbTimestamp.c_str(), systemVersionsInfo.success ? "true" : "false");
        LOGINFO("getSystemVersions_v2 - end");
        returnResponse(systemVersionsInfo.success);
    }

    uint32_t SystemServices::requestSystemUptime_v2(const JsonObject& parameters, JsonObject& response)
    {
        LOGINFO("requestSystemUptime_v2 - start");

        string systemUptime;
        bool success = false;
        _systemServices->RequestSystemUptime(systemUptime, success);

        if (!systemUptime.empty()) {
            response["systemUptime"] = systemUptime;
        }
        response["success"] = success;

        LOGINFO("requestSystemUptime_v2 - systemUptime: %s, success: %s",
                systemUptime.c_str(), success ? "true" : "false");
        LOGINFO("requestSystemUptime_v2 - end");
        returnResponse(success);
    }

    uint32_t SystemServices::getFirmwareUpdateState_v2(const JsonObject& parameters, JsonObject& response)
    {
        LOGINFO("getFirmwareUpdateState_v2 - start");

        int firmwareUpdateState = 0;
        bool success = false;
        _systemServices->GetFirmwareUpdateState(firmwareUpdateState, success);

        response["firmwareUpdateState"] = firmwareUpdateState;
        response["success"] = success;

        LOGINFO("getFirmwareUpdateState_v2 - firmwareUpdateState: %d, success: %s",
                firmwareUpdateState, success ? "true" : "false");
        LOGINFO("getFirmwareUpdateState_v2 - end");
        returnResponse(success);
    }

    uint32_t SystemServices::getDownloadedFirmwareInfo_v2(const JsonObject& parameters, JsonObject& response)
    {
        LOGINFO("getDownloadedFirmwareInfo_v2 - start");

        WPEFramework::Exchange::ISystemServices::DownloadedFirmwareInfo downloadedFirmwareInfo{};
        downloadedFirmwareInfo.success = false;
        _systemServices->GetDownloadedFirmwareInfo(downloadedFirmwareInfo);

        const auto addField = [&response](const char* key, const string& value) {
            if (!value.empty()) {
                response[key] = value;
            }
        };

        response["currentFWVersion"] = downloadedFirmwareInfo.currentFWVersion;
        response["downloadedFWVersion"] = downloadedFirmwareInfo.downloadedFWVersion;
        response["downloadedFWLocation"] = downloadedFirmwareInfo.downloadedFWLocation;
        response["isRebootDeferred"] = downloadedFirmwareInfo.isRebootDeferred;
        response["success"] = downloadedFirmwareInfo.success;
        response["SysSrv_Status"] = static_cast<int>(downloadedFirmwareInfo.sysSrvStatus);
        addField("errorMessage", downloadedFirmwareInfo.errorMessage);

        LOGINFO("getDownloadedFirmwareInfo_v2 - currentFWVersion: %s, downloadedFWVersion: %s, downloadedFWLocation: %s, isRebootDeferred: %s, success: %s",
                downloadedFirmwareInfo.currentFWVersion.c_str(), downloadedFirmwareInfo.downloadedFWVersion.c_str(),
                downloadedFirmwareInfo.downloadedFWLocation.c_str(), downloadedFirmwareInfo.isRebootDeferred ? "true" : "false",
                downloadedFirmwareInfo.success ? "true" : "false");
        LOGINFO("getDownloadedFirmwareInfo_v2 - end");
        returnResponse(downloadedFirmwareInfo.success);
    }

    uint32_t SystemServices::getSerialNumber_v2(const JsonObject& parameters, JsonObject& response)
    {
        LOGINFO("getSerialNumber_v2 - start");

        string serialNumber;
        bool success = false;
        _systemServices->GetSerialNumber(serialNumber, success);

        if (!serialNumber.empty()) {
            response["serialNumber"] = serialNumber;
        }
        response["success"] = success;

        LOGINFO("getSerialNumber_v2 - serialNumber: %s, success: %s",
                serialNumber.c_str(), success ? "true" : "false");
        LOGINFO("getSerialNumber_v2 - end");
        returnResponse(success);
    }

    uint32_t SystemServices::getFirmwareUpdateInfo_v2(const JsonObject& parameters, JsonObject& response)
    {
        LOGINFO("getFirmwareUpdateInfo_v2 - start");

        string GUID = parameters.HasLabel("GUID") ? parameters["GUID"].String() : "";
        bool asyncResponse = false;
        bool success = false;
        _systemServices->GetFirmwareUpdateInfo(GUID, asyncResponse, success);

        response["asyncResponse"] = asyncResponse;
        response["success"] = success;

        LOGINFO("getFirmwareUpdateInfo_v2 - GUID: %s, asyncResponse: %s, success: %s",
                GUID.c_str(), asyncResponse ? "true" : "false", success ? "true" : "false");
        LOGINFO("getFirmwareUpdateInfo_v2 - end");
        returnResponse(success);
    }

    uint32_t SystemServices::setPowerState_v2(const JsonObject& parameters, JsonObject& response)
    {
        LOGINFO("setPowerState_v2 - start");

        string powerState = parameters.HasLabel("powerState") ? parameters["powerState"].String() : "";
        string standbyReason = parameters.HasLabel("standbyReason") ? parameters["standbyReason"].String() : "";

        uint32_t SysSrv_Status = 0;
        string errorMessage;
        bool success = false;

        _systemServices->SetPowerState(powerState, standbyReason, SysSrv_Status, errorMessage, success);

        if (!errorMessage.empty()) {
            response["message"] = errorMessage;
        }
        response["success"] = success;
        response["SysSrv_Status"] = static_cast<int>(SysSrv_Status);

        LOGINFO("setPowerState_v2 - powerState: %s, standbyReason: %s, success: %s, SysSrv_Status: %u",
                powerState.c_str(), standbyReason.c_str(),
                success ? "true" : "false", SysSrv_Status);
        LOGINFO("setPowerState_v2 - end");
        returnResponse(success);
    }

    uint32_t SystemServices::uploadLogsAsync_v2(const JsonObject& parameters, JsonObject& response)
    {
        LOGINFO("uploadLogsAsync_v2 - start");

        WPEFramework::Exchange::ISystemServices::SystemResult result{};
        result.success = false;
        _systemServices->UploadLogsAsync(result);

        response["success"] = result.success;

        LOGINFO("uploadLogsAsync_v2 - success: %s", result.success ? "true" : "false");
        LOGINFO("uploadLogsAsync_v2 - end");
        returnResponse(result.success);
    }
} // namespace Plugin
} // namespace WPEFramework
