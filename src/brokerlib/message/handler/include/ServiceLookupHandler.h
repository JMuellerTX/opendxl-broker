/******************************************************************************
 * Copyright (c) 2018 McAfee, LLC - All Rights Reserved.
 *****************************************************************************/

#ifndef SERVICELOOKUPHANDLER_H_
#define SERVICELOOKUPHANDLER_H_

#include "core/include/CoreOnStoreMessageHandler.h"
#include "serviceregistry/include/ServiceRegistration.h"
#include "serviceregistry/include/ZoneServices.h"
#include <set>
#include <string>

namespace dxl {
namespace broker {
namespace message {
namespace handler {

/**
 * Handler for looking up the service to handle an incoming request
 */
class ServiceLookupHandler : public dxl::broker::core::CoreOnStoreMessageHandler
{
public:
    /** Constructor */
    ServiceLookupHandler() {};

    /** Destructor */
    virtual ~ServiceLookupHandler() {}

    /** {@inheritDoc} */
    bool onStoreMessage( dxl::broker::core::CoreMessageContext* context,
        struct cert_hashes *certHashes ) const;

private:

    /**
     * Handles the processing of a DXL request
     *
     * @return  Whether the message should be propagated
     */
    bool handleRequest(
        const dxl::broker::core::CoreMessageContext* context,
        dxl::broker::message::DxlRequest* request ) const;

    /**
     * Whether the specified service may receive the specified event as a request
     *
     * @param   service The service that would receive the request
     * @param   mappedTopics The registered event topics (including wildcards) matching the event
     * @param   prefix The request prefix that was found for the event
     * @param   eventTopic The topic of the event
     * @param   requestTopic The topic of the request
     * @param   event The event
     * @return  Whether the service may receive the event as a request
     */
    bool isEventToRequestAllowed(
        const dxl::broker::service::serviceRegistrationPtr_t& service,
        const std::set<std::string>& mappedTopics, const std::string& prefix, const char* eventTopic,
        const char* requestTopic, dxl::broker::message::DxlEvent* event ) const;

    /**
     * Handles the processing of a DXL event
     *
     * @param   context The message context
     * @param   event The event
     * @param   certHashes The certificate hashes associated with the source of the event
     * @return  Whether the message should be propagated
     */
    bool handleEvent(
        dxl::broker::core::CoreMessageContext* context,
        dxl::broker::message::DxlEvent* event, struct cert_hashes* certHashes ) const;

    /**
     * Handles the processing of a DXL error response
     *
     * @return    Whether the message should be propagated
     */
    bool handleErrorResponse(
        dxl::broker::core::CoreMessageContext* context,
        dxl::broker::message::DxlErrorResponse* errorResponse ) const;

    /**
     * Finds the service for the specified topic
     *
     * @param   topic The topic to find the service for
     * @param   tenantGuid The tenant GUID to find the service for (Optional)
     * @param   filter Additional condition the service must meet (Optional)
     * @return  The service to use for the specified topic
     */
    dxl::broker::service::serviceRegistrationPtr_t findServiceForTopic(
        const char* topic,
        const char* tenantGuid = "",
        const dxl::broker::service::serviceFilter_t& filter = dxl::broker::service::serviceFilter_t() ) const;
};

} /* namespace handler */
} /* namespace message */
} /* namespace broker */
} /* namespace dxl */

#endif /* SERVICELOOKUPHANDLER_H_ */
