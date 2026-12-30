/******************************************************************************
 * Copyright (c) 2018 McAfee, LLC - All Rights Reserved.
 *****************************************************************************/

#ifndef SERVICEREGISTRY_H_
#define SERVICEREGISTRY_H_

#include "include/unordered_map.h"
#include "brokerconfiguration/include/BrokerConfigurationServiceListener.h"
#include "core/include/CoreMaintenanceListener.h"
#include "serviceregistry/include/ServiceRegistration.h"
#include "serviceregistry/include/TopicServices.h"
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <set>

namespace dxl {
namespace broker {
/** Namespace for DXL service-related declarations */
namespace service {

/** The service zones by node (broker or hub) */
typedef unordered_map<std::string,ServiceZoneList> serviceZonesByNode_t;

/** The service zones by node pointer type */
typedef std::shared_ptr<serviceZonesByNode_t> serviceZonesByNodePtr_t;

/**
 * The maximum number of request channels per service
 */
const size_t MAX_REQUEST_CHANNELS_PER_SERVICE = 1000;

/**
 * Orders topics by their length first.
 *
 * Each level of the topic of a message is looked up as a wildcard. Clients choose the topics of
 * messages as well as those of registrations, and both can have 64 KB. Hashing up to 200 wildcards
 * for each message would take far too long, and so would comparing them to registered topics that
 * only differ at the end. This way only those with the very same length have to be compared.
 */
struct TopicLess
{
    bool operator()( const std::string& lhs, const std::string& rhs ) const
    {
        return lhs.length() != rhs.length() ? lhs.length() < rhs.length() : lhs < rhs;
    }
};

/**
 * Event to request prefixes the services asked for (by event topic, or by client GUID).
 *
 * Not a hash map, just as the services by topic: see TopicLess.
 */
typedef std::map<std::string,std::set<std::string>,TopicLess> eventToRequestPrefixes_t;

/** The name of the event to request topic meta-data property */
const char EVENT_TO_REQUEST_TOPIC_PROP[] = "eventToRequestTopic";

/** The name of the event to request prefix meta-data property */
const char EVENT_TO_REQUEST_PREFIX_PROP[] = "eventToRequestPrefix";

/**
 * The maximum number of event to request prefixes per client. An event is sent as a request once
 * for each prefix, so this limits how often a client can multiply an event. A client is identified
 * by its GUID (the thumbprint of its certificate), not by its instance GUID. Otherwise it could
 * avoid the limit by opening more connections.
 */
const size_t EVENT_TO_REQUEST_MAX_PREFIXES_PER_CLIENT = 32;

/**
 * Registry containing the different services that are available to service requests.
 * Each service has a set of topics (or channels) that they support. This registry will
 * be used to select the appropriate service to handle a given request (point-to-point).
 */
class ServiceRegistry : 
    public dxl::broker::BrokerConfigurationServiceListener,
    public dxl::broker::core::CoreMaintenanceListener
{
    friend class TopicServices;

public:
    /** Destructor */
    virtual ~ServiceRegistry() {}

    /**
     * Returns the single service instance
     * 
     * @return  The single service instance
     */
    static ServiceRegistry& getInstance();

    /**
     * Registers the specified service with the registry
     *
     * @param   reg The service registration
     */
    void registerService( serviceRegistrationPtr_t reg );

    /**
     * Unregisters the service with the specified GUID. 
     *
     * @param   serviceGuid The GUID of the service to unregister
     * @param   fireEvent Whether to fire an event informing other brokers of the unregistration
     */
    void unregisterService( const std::string& serviceGuid, bool fireEvent = true );

    /**
     * Unregisters the service with the specified GUID. The service will only be unregistered
     * if the client guid and client tenant guid match the guids associated with the service that
     * is attempting to be unregistered
     *
     * @param   serviceGuid The GUID of the service to unregister
     * @param   clientGuid The GUID of the client attempting to unregister
     * @param   clientTenantGuid The tenant GUID of the client attempting to unregister
     * @param   fireEvent Whether to fire an event informing other brokers of the unregistration
     */
    void unregisterService( 
        const std::string& serviceGuid, const std::string& clientGuid, const std::string& clientTenantGuid, 
        bool fireEvent = true );

    /**
     * Unregisters the specified service
     *
     * @param   reg The service to unregister
     * @param   fireEvent Whether to fire an event informing other brokers of the unregistration
     * @param   rebuildPrefixes Whether to rebuild the mapping of event topics to request prefixes
     *          (if applicable). Otherwise the caller has to do it.
     */
    void doUnregisterService( serviceRegistrationPtr_t reg, bool fireEvent, bool rebuildPrefixes = true );

    /**
     * Finds the service with the specified GUID
     *
     * @param   serviceGuid The GUID of the service
     * @return  The service or an empty pointer
     */
    serviceRegistrationPtr_t findService( const std::string& serviceGuid ) const;

    /**
     * Finds the service with the specified GUID and the specified tenant GUID
     *
     * @param   serviceGuid The GUID of the service
     * @param   targetServiceTenantGuid The tenant GUID to find the service for
     * @return  The service or an empty pointer
     */
    serviceRegistrationPtr_t findService( const std::string& serviceGuid, const char* targetServiceTenantGuid ) const;

    /**
     * Returns the next service for processing a request on the specified topic and, optionally, the
     * specified tenant GUID
     *
     * @param   topic The topic
     * @param   targetServiceTenantGuid The tenant GUID to find the service for
     * @return  The next service for processing a request on the specified topic
     */
    serviceRegistrationPtr_t getNextService( const std::string& topic, const char* targetServiceTenantGuid = "",
        const serviceFilter_t& filter = serviceFilter_t() );

    /**
     * Returns the services that are the specified service type and, optionally, the specified tenant GUID
     *
     * @param   serviceType The service type
     * @param   tenantGuid The tenant GUID to find the service for
     * @return  The list of services of the specified type
     */
    const std::vector<serviceRegistrationPtr_t> findServicesByType( 
        const std::string& serviceType, const char* tenantGuid = "" ) const;
    
    /**
     * Returns the request prefixes for the specified event topic
     *
     * @param   eventTopic The event topic (possibly a wildcard), exactly as a service registered it
     * @return  The request prefixes for the specified event topic (empty if there are none)
     */
    std::set<std::string> getRequestPrefixesForEvent( const std::string& eventTopic ) const;

    /**
     * Returns whether services are registered that will accept requests via transforming
     * events.
     *
     * @return  Whether services are registered that will accept requests via transforming
     *          events.
     */
    bool isEventToRequestEnabled() const { return !m_eventToRequestPrefixes.empty(); }
    
    /**
     * Returns all services and, optionally, the specified tenant GUID
     *
     * @param   tenantGuid The tenant GUID to find the service for
     * @return  The list of all services
     */
    const std::vector<serviceRegistrationPtr_t> getAllServices( const char* tenantGuid = ""  ) const;

    /**
     * Sends service registration events for all local services that are registered
     */
    void sendServiceRegistrationEvents() const;

    /**
     * Checks the registered services TTL values. If they have expired, they are removed
     * from the service registry.
     */
    void checkServiceTtls();

    /**
     * Dump state of the registry
     */
    friend std::ostream& operator<<( std::ostream &out, const ServiceRegistry &reg );

    /** {@inheritDoc} */
    void onConfigurationUpdated( std::shared_ptr<const dxl::broker::BrokerConfiguration> brokerConfig );

    /** {@inheritDoc} */
    void onCoreMaintenance( time_t time );

    /**
     * Get the number of Local Services
     *
     * @return  Then number of local services
     */
    unsigned int getLocalSvcCounter() const;

private:
    /** Constructor */
    ServiceRegistry();

    /**
     * Sends a service registration event to other brokers informing of local service 
     * registrations.
     *
     * @param   reg The service registration
      */
    void sendServiceRegistrationEvent( serviceRegistrationPtr_t reg ) const;

    /**
     * Sends a service unregistration event to other brokers informing of local service 
     * unregistrations.
     *
     * @param   reg The service registration
     */
    void sendServiceUnregistrationEvent( serviceRegistrationPtr_t reg ) const;

    /**
     * Sets the service zones by node (hub or broker)
     *
     * @param   zonesByNode The service zones by node (hub or broker)
     */
    void setServiceZonesByNode( serviceZonesByNodePtr_t zonesByNode );

    /**
     * Returns the service zones by node (hub or broker)
     *
     * @return  The service zones by node (hub or broker)
     */
    serviceZonesByNodePtr_t getServiceZonesByNode() const;

    /**
     * Clears all service zones. They will be recalculated on the next request.
     */
    void clearServiceZones();

    /**
     * Increment the number of Local Services Register
     */
    void incLocalSvc( serviceRegistrationPtr_t reg );

    /**
     * Decrement the number of locals Services Registers
     */
    void decLocalSvc( serviceRegistrationPtr_t reg );

    /**
     * Rebuilds the mapping of event topics to request prefixes. A prefix that is accepted remains
     * so for as long as a service of the client uses it, even if the client has too many prefixes.
     */
    void rebuildEventToRequestPrefixMap();

    /**
     * Whether events on the specified topic may be transformed into requests. The topic may
     * end with a wildcard ("/foo/#"), but must not match every topic or be a broker event.
     *
     * @param   eventTopic The event topic, as specified in the meta-data of a service
     * @return  Whether events on the specified topic may be transformed into requests
     */
    static bool isEventToRequestTopicAllowed( const std::string& eventTopic );

    /**
     * Adds event to request mapping for the specified service
     *
     * @param   regPtr The registration
     * @param   warn Whether to log a warning if parts of the mapping are ignored
     */
    void addEventToRequestPrefix( const serviceRegistrationPtr_t& regPtr, bool warn );
    
    /**
     * Adds the specified service to the registry 
     *
     * @param   reg The service registration
     */
    void addService( const serviceRegistrationPtr_t reg );

    /**
     * Updates an existing service within the registry
     *
     * @param   existingReg The existing service registration
     * @param   reg The new service registration
     * @return  Whether the new registration was accepted (false if it was ignored)
     */
    bool updateService( serviceRegistrationPtr_t existingReg, const serviceRegistrationPtr_t reg );

    /** Service registrations by service identifier */
    unordered_map<std::string, serviceRegistrationPtr_t> m_servicesById;
    /** Service GUIDs by service type */
    std::multimap<std::string, serviceRegistrationPtr_t> m_servicesByType;
    /** Services mapped by topic (not a hash map, see TopicLess) */
    std::map<std::string, topicServicesPtr_t, TopicLess> m_servicesByTopic;
    /** Mutex used when updating service state */
    mutable std::mutex m_mutex;
    /** service zones by node (hub or broker) */
    serviceZonesByNodePtr_t m_zonesByNode;
    /** The last TTL check time */
    time_t m_ttlCheckTime;
    /** Whether the broker configuration has changed */
    bool m_brokerConfigChanged;
    /** number of local services register*/
    unsigned int m_localSvcCounter;
    /** The event to request prefixes map */
    eventToRequestPrefixes_t m_eventToRequestPrefixes;
    /** The event to request prefixes by client GUID */
    eventToRequestPrefixes_t m_eventToRequestPrefixesByClient;
};

} /* namespace service */
} /* namespace broker */
} /* namespace dxl */

#endif /* SERVICEREGISTRY_H_ */
