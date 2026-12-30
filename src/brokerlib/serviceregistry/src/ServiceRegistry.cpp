/******************************************************************************
 * Copyright (c) 2018 McAfee, LLC - All Rights Reserved.
 *****************************************************************************/

#include "include/brokerlib.h"
#include "include/BrokerSettings.h"
#include "include/SimpleLog.h"
#include "include/unordered_map.h"
#include "brokerconfiguration/include/BrokerConfigurationService.h"
#include "message/include/DxlMessageService.h"
#include "message/include/DxlMessageConstants.h"
#include "message/payload/include/ServiceRegistryRegisterEventPayload.h"
#include "message/payload/include/ServiceRegistryUnregisterEventPayload.h"
#include "serviceregistry/include/ServiceRegistry.h"
#include "metrics/include/TenantMetricsService.h"
#include "dxlcommon.h"
#include "LogLimiter.h"

#include <cstring>

using namespace SimpleLogger;
using namespace std;
using namespace dxl::broker;
using namespace dxl::broker::message;
using namespace dxl::broker::message::payload;
using namespace dxl::broker::metrics;

namespace dxl {
namespace broker {
namespace service {

/** {@inheritDoc} */
ServiceRegistry& ServiceRegistry::getInstance()
{
    static ServiceRegistry instance;
    return instance;
}

/** {@inheritDoc} */
ServiceRegistry::ServiceRegistry() : 
    m_zonesByNode( new serviceZonesByNode_t() ), 
    m_ttlCheckTime( 0 ), 
    m_brokerConfigChanged( false ),
    m_localSvcCounter ( 0 )
{
    // Add listener to broker configuration
    BrokerConfigurationService::Instance()->addListener( this );

    // Add maintenance listener
    getCoreInterface()->addMaintenanceListener( this );
}

/** {@inheritDoc} */
void ServiceRegistry::setServiceZonesByNode( serviceZonesByNodePtr_t zonesByNode )
{
    // Lock when setting service zones (invoked typically via MA threads)
    unique_lock<mutex> lck( m_mutex );

    m_zonesByNode = zonesByNode;

    if( SL_LOG.isDebugEnabled() )
    {
        SL_START << "ServiceRegistry::setServiceZonesByNode" << SL_DEBUG_END; 
        for( auto iter = m_zonesByNode->begin(); iter != m_zonesByNode->end(); iter++ )
        {
            SL_START << "    node: " << iter->first << SL_DEBUG_END; 
            for( auto iter2 = iter->second.begin(); iter2 != iter->second.end(); iter2++ )
            {
                SL_START << "        " << *iter2 << SL_DEBUG_END; 
            }
        }
    }
}

/** {@inheritDoc} */
serviceZonesByNodePtr_t ServiceRegistry::getServiceZonesByNode() const
{
    // Lock when getting service zones (setter is called by MA, etc.)
    unique_lock<mutex> lck( m_mutex );

    return m_zonesByNode;
}

/** {@inheritDoc} */
void ServiceRegistry::incLocalSvc( serviceRegistrationPtr_t reg )
{
    if ( reg->isLocal() )
    {
        m_localSvcCounter++;
    }
}

/** {@inheritDoc} */
void ServiceRegistry::decLocalSvc( serviceRegistrationPtr_t reg )
{
    
    if ( reg->isLocal() )
    {
        m_localSvcCounter--;
    }
}

/** {@inheritDoc} */
 unsigned int ServiceRegistry::getLocalSvcCounter(  ) const 
{
    return m_localSvcCounter;
}

/**
 * Returns whether the topic of a registration is within the limits. The brokers use topics as C
 * strings, so what is checked must not end at a NUL.
 *
 * @param   topic The topic
 * @return  Whether the topic is within the limits
 */
static bool isTopicValid( const std::string& topic )
{
    return topic.find( '\0' ) == std::string::npos && dxl_is_topic_size_valid( topic.c_str() );
}

/** {@inheritDoc} */
void ServiceRegistry::registerService( serviceRegistrationPtr_t reg )
{    
    if( reg->getServiceGuid().empty() )
    {
        throw runtime_error( "Empty service GUID" );
    }

    // A request cannot have a topic that is too large, and each channel is compared to those
    const unordered_set<string> channels = reg->getRequestChannels();
    if( channels.size() > MAX_REQUEST_CHANNELS_PER_SERVICE )
    {
        throw runtime_error( "Service registration has too many request channels" );
    }
    for( auto iter = channels.begin(); iter != channels.end(); ++iter )
    {
        if( !isTopicValid( *iter ) )
        {
            throw runtime_error( "Service registration has a request channel that is too long, "
                "has too many levels or contains a NUL character" );
        }
    }

    serviceRegistrationPtr_t existingReg = findService( reg->getServiceGuid() );
    bool regExists = existingReg.get() != 0;
    bool isAccepted = true;

    if( !regExists ) 
    {
        // Add the new service
        addService( reg );
    }
    else
    {
        // If the service already exists, and the client and tenant guids match, 
        // attempt to update it.
        if( ( reg->getClientGuid() == existingReg->getClientGuid() ) &&
            ( reg->getClientTenantGuid() == existingReg->getClientTenantGuid() ) )
        {
            isAccepted = updateService( existingReg, reg );
        }
        else 
        {    
            // The client GUIDs do not match the registered service, reject the registration
            static common::LogLimiter limiter(
                common::LogLimiter::LEVEL_INFO, "service updates with client-related GUIDs that do not match" );
            if( limiter.hit() > 0 && SL_LOG.isInfoEnabled() )
                SL_START << "The service could not be updated, its client-related GUIDS do not match: "
                    << " serviceGuid=" << common::toLogText( reg->getServiceGuid().c_str() )
                    << ", clientGuid=" << existingReg->getClientGuid() << ":" << reg->getClientGuid()
                    << ", clientTenantGuid=" << existingReg->getClientTenantGuid() << ":" << reg->getClientTenantGuid()                    
                    <<  SL_INFO_END;            
            throw runtime_error( "Service registration client/tenant GUID mismatch" );
        }
    }

    if( isAccepted && ( !BrokerSettings::isMultiTenantModeEnabled() || reg->isOps() ) )
    {
        // Check for event to request related properties
        addEventToRequestPrefix( reg, true );
    }

    // Send a register event to the other brokers if it is a local service
    sendServiceRegistrationEvent( reg );
}

/** {@inheritDoc} */
void ServiceRegistry::unregisterService( const std::string& serviceGuid, bool fireEvent )
{
    serviceRegistrationPtr_t reg = findService( serviceGuid );
    if( reg.get() )
    {
        doUnregisterService( reg, fireEvent );
    }
}

/** {@inheritDoc} */
void ServiceRegistry::unregisterService( 
    const std::string& serviceGuid, const std::string& clientGuid, const std::string& clientTenantGuid,
    bool fireEvent )
{
    // Service is found and the client and client tenant guids match
    serviceRegistrationPtr_t reg = findService( serviceGuid );
    if( reg.get() && 
        ( clientGuid == reg->getClientGuid() ) && 
        ( clientTenantGuid == reg->getClientTenantGuid() ) )
    {
        doUnregisterService( reg, fireEvent );
    }
}

/** {@inheritDoc} */
void ServiceRegistry::doUnregisterService( serviceRegistrationPtr_t reg, bool fireEvent, bool rebuildPrefixes )
{
    // Service is found and the client and client tenant guids match
    if( reg.get() )
    {
        // Remove from by service identifier
        m_servicesById.erase( reg->getServiceGuid() );

        // Remove from by service type
        auto equalResult = m_servicesByType.equal_range( reg->getServiceType() );
        for( auto iter = equalResult.first; iter != equalResult.second; iter++ )
        {
            if( iter->second->getServiceGuid() == reg->getServiceGuid() )
            {
                m_servicesByType.erase( iter );
                break;
            }
        }

        // Remove from service by channels (topics)
        const unordered_set<string> channels = reg->getRequestChannels();
        for( auto channelIter = channels.begin(); channelIter != channels.end(); channelIter++ )
        {
            const string topic = *channelIter;
            auto servicesByTopic = m_servicesByTopic.find( topic );
            if( servicesByTopic != m_servicesByTopic.end() ) 
            {
                topicServicesPtr_t topicServicesPtr = servicesByTopic->second;
                topicServicesPtr->removeService( reg );
                if( topicServicesPtr->getServicesSize() == 0 )
                {
                    m_servicesByTopic.erase( topic );
                }
            }            
        }
        // Decrement # of Local Services Register
        decLocalSvc( reg );

        if( BrokerSettings::isMultiTenantModeEnabled() && !reg->isOps() )
        {
            TenantMetricsService::getInstance().updateTenantServiceCount( reg->getClientTenantGuid().c_str(), -1 );
        }

        if( rebuildPrefixes && ( !BrokerSettings::isMultiTenantModeEnabled() || reg->isOps() ) )
        {
            // Reset event to to request map if applicable
            unordered_map<std::string, std::string> md = reg->getMetaData();
            auto hasEventMapping = md.find( EVENT_TO_REQUEST_PREFIX_PROP );
            if( hasEventMapping != md.end() )
            {
                rebuildEventToRequestPrefixMap();

                if( SL_LOG.isDebugEnabled() )
                    SL_START << "Removed event to request: " << hasEventMapping->second
                        << ", mapSize: " << m_eventToRequestPrefixes.size() << SL_DEBUG_END;
            }
        }

        // Send an unregister event to the other brokers if it is a local service
        if( fireEvent )
        {
            sendServiceUnregistrationEvent( reg );
        }
    }
}


/** {@inheritDoc} */
void ServiceRegistry::addService( const serviceRegistrationPtr_t reg ) 
{
    if( SL_LOG.isDebugEnabled() )
            SL_START << "Service registered: " << reg->getServiceGuid() << 
                ", performing full registration." << SL_DEBUG_END;    

    // Register by service identifier
    m_servicesById[ reg->getServiceGuid() ] = reg;        
        
    // Register service identifier by server type 
    m_servicesByType.insert( 
        pair<string,serviceRegistrationPtr_t>( reg->getServiceType(), reg ) );
        
    // Register service by channels (topics)
    const unordered_set<string> channels = reg->getRequestChannels();
    for( auto iter = channels.begin(); iter != channels.end(); iter++ )
    {
        const string topic = *iter;
        topicServicesPtr_t topicServicesPtr;
        auto topicServicesIter = m_servicesByTopic.find( topic );
        if( topicServicesIter == m_servicesByTopic.end() )
        {
            topicServicesPtr = shared_ptr<TopicServices>( new TopicServices( topic ) );
            m_servicesByTopic[ topic ] = topicServicesPtr;
        }
        else
        {
            topicServicesPtr = topicServicesIter->second;
        }
        topicServicesPtr->addService( reg );
    }
    // Increment the number of local Svc register
    incLocalSvc( reg );

    if( BrokerSettings::isMultiTenantModeEnabled() && !reg->isOps() )
    {
        TenantMetricsService::getInstance().updateTenantServiceCount( reg->getClientTenantGuid().c_str(), 1 );
    }
}

/** {@inheritDoc} */
bool ServiceRegistry::updateService( serviceRegistrationPtr_t existingReg, const serviceRegistrationPtr_t reg )
{
    if( ( existingReg->getBrokerGuid() != reg->getBrokerGuid() ) &&
        ( reg->getTtlMins() < existingReg->getAdjustedTtlMins() ) )
    {
        if( SL_LOG.isDebugEnabled() )
            SL_START << "Ignoring service registration for : " << reg->getServiceGuid() << 
                " TTL: " << reg->getTtlMins() << " is less than local TTL: " <<
                existingReg->getAdjustedTtlMins() << SL_DEBUG_END;

        return false;
    }

    // Check to see if the service is already registered and whether it is
    // the same. If it is, update its meta-data, TTL, and registration time.
    if( existingReg->getRequestChannels() == reg->getRequestChannels() &&
        existingReg->getBrokerGuid() == reg->getBrokerGuid() &&
        existingReg->getClientGuid() == reg->getClientGuid() &&
        existingReg->getClientInstanceGuid() == reg->getClientInstanceGuid() &&
        existingReg->getServiceType() == reg->getServiceType() &&
        existingReg->getMetaData() == reg->getMetaData() &&
        existingReg->getTargetTenantGuids() == reg->getTargetTenantGuids() &&
        existingReg->isManagedClient() == reg->isManagedClient() &&
        existingReg->getCertificates() == reg->getCertificates() )
    {
        if( SL_LOG.isDebugEnabled() )
            SL_START << "Service re-registered: " << reg->getServiceGuid() << 
                ", updating TTL." << SL_DEBUG_END;
        // Copy TTL, meta-data, and registration time
        existingReg->setTtlMins( reg->getTtlMins() );
        existingReg->setMetaData( reg->getMetaData() );
        existingReg->setRegistrationTime( reg->getRegistrationTime() );
    }
    else
    {
        // Unregister the service if it is already registered
        // Do not fire an event, as we will be sending another registration
        // event. We do not need to validate the service-related guids since
        // that validation has already occurred prior to this method being called.
        doUnregisterService( existingReg, false, false );
        //Re-register the service
        addService( reg );

        // Not before the service is registered again. Otherwise it would lose its event to request
        // prefix to another one of a client that has too many.
        if( ( !BrokerSettings::isMultiTenantModeEnabled() || existingReg->isOps() ) &&
            existingReg->getMetaData().count( EVENT_TO_REQUEST_PREFIX_PROP ) > 0 )
        {
            rebuildEventToRequestPrefixMap();
        }
    }

    return true;
}

/** {@inheritDoc} */
serviceRegistrationPtr_t ServiceRegistry::findService( const std::string& serviceGuid ) const
{
    auto iter = m_servicesById.find( serviceGuid );
    if( iter != m_servicesById.end() )
    {
        return iter->second;
    }
    return serviceRegistrationPtr_t();
}


/** {@inheritDoc} */
serviceRegistrationPtr_t ServiceRegistry::findService( 
    const std::string& serviceGuid, const char* targetServiceTenantGuid ) const
{
    serviceRegistrationPtr_t service = findService( serviceGuid );
    if( service.get() && service->isServiceAvailable( targetServiceTenantGuid ) )
    {
        return service;
    } 
    return serviceRegistrationPtr_t();
}

/** {@inheritDoc} */
const vector<serviceRegistrationPtr_t> ServiceRegistry::findServicesByType(
    const string& serviceType, const char* targetServiceTenantGuid ) const
{
    vector<serviceRegistrationPtr_t> services;
    auto servicesRet = m_servicesByType.equal_range( serviceType );
    for( auto iter = servicesRet.first; iter != servicesRet.second; iter++ )
    {
        if( iter->second->isServiceAvailable( targetServiceTenantGuid ) )
        {
            services.push_back( iter->second );
        }
    }
    return services;
}

/** {@inheritDoc} */
const std::vector<serviceRegistrationPtr_t> ServiceRegistry::getAllServices( const char* targetServiceTenantGuid ) const
{    
    vector<serviceRegistrationPtr_t> services;    
    for( auto iter = m_servicesById.begin(); iter != m_servicesById.end(); iter++ )
    {
        if ( iter->second->isServiceAvailable( targetServiceTenantGuid ) )
        {
            services.push_back( iter->second );
        }
    }
    return services;
}

/** {@inheritDoc} */
serviceRegistrationPtr_t ServiceRegistry::getNextService(
    const string& topic, const char* targetServiceTenantGuid, const serviceFilter_t& filter )
{
    auto servicesByTopic = m_servicesByTopic.find( topic );
    if( servicesByTopic != m_servicesByTopic.end() )
    {
        // Next service for topic
        return servicesByTopic->second->getNextService( targetServiceTenantGuid, filter );
    }

    // Empty pointer
    return serviceRegistrationPtr_t();
}

/** {@inheritDoc} */
void ServiceRegistry::sendServiceRegistrationEvent( serviceRegistrationPtr_t reg ) const
{
    // Send a register event to the other brokers if it is a local service
    if( reg->isLocal() )
    {
        DxlMessageService& messageService = DxlMessageService::getInstance();
        shared_ptr<DxlEvent> registerEvent = messageService.createEvent();
        registerEvent->setPayload( ServiceRegistryRegisterEventPayload( *reg ) );
        // In multi-tenant environments if the service is non-ops only send the service registration
        // event to the tenant owning the service and ops
        if( BrokerSettings::isMultiTenantModeEnabled() && !reg->isOps() )
        {
            const char* tenantGuids[] = { reg->getClientTenantGuid().c_str() };
            registerEvent->setDestinationTenantGuids( tenantGuids, 1 );
        }
        messageService.sendMessage( 
            DxlMessageConstants::CHANNEL_DXL_SVCREGISTRY_REGISTER_EVENT, *registerEvent );
    }
}

/** {@inheritDoc} */
void ServiceRegistry::sendServiceUnregistrationEvent( serviceRegistrationPtr_t reg ) const
{
    if( reg->isLocal() )
    {            
        DxlMessageService& messageService = DxlMessageService::getInstance();
        shared_ptr<DxlEvent> unregisterEvent = messageService.createEvent();
        unregisterEvent->setPayload( ServiceRegistryUnregisterEventPayload( reg->getServiceGuid() ) );
        // In multi-tenant environments if the service is non-ops only send the service unregistration
        // event to the tenant owning the service and ops
        if( BrokerSettings::isMultiTenantModeEnabled() && !reg->isOps() )
        {
            const char* tenantGuids[] = { reg->getClientTenantGuid().c_str() };
            unregisterEvent->setDestinationTenantGuids( tenantGuids, 1 );
        }
        messageService.sendMessage( 
            DxlMessageConstants::CHANNEL_DXL_SVCREGISTRY_UNREGISTER_EVENT, *unregisterEvent );
    }
}

/** {@inheritDoc} */
void ServiceRegistry::sendServiceRegistrationEvents() const
{
    for( auto iter = m_servicesById.begin(); 
            iter != m_servicesById.end(); iter++ )
    {
        if( !iter->second->isExpired() )
        {
            // Create a copy of the registration
            shared_ptr<ServiceRegistration> copy = 
                shared_ptr<ServiceRegistration>( new ServiceRegistration( (*iter->second) ) );

            // Reset the registration time and TTL (based on current time)
            copy->resetRegistrationTime();

            // Send the registration event
            sendServiceRegistrationEvent( copy );
        }
    }
}
 
/** {@inheritDoc} */
void ServiceRegistry::checkServiceTtls()
{
    if( SL_LOG.isDebugEnabled() )
        SL_START << "checkServiceTtls" << SL_DEBUG_END;

    for( auto iter = m_servicesById.begin(); 
        iter != m_servicesById.end(); )
    {
        if( iter->second->isExpired() )
        {
            string serviceGuid = iter->first;
            serviceRegistrationPtr_t reg = iter->second;
            iter++;

            if( SL_LOG.isInfoEnabled() )
                SL_START << "Service TTL expired, unregistering: " 
                    << common::toLogText( serviceGuid.c_str() ) << SL_INFO_END;

            unregisterService( serviceGuid );
        }
        else
        {
            iter++;
        }
    }
}

/** {@inheritDoc} */
void ServiceRegistry::onConfigurationUpdated( std::shared_ptr<const BrokerConfiguration> brokerConfig )
{    
    // Build service zone map
    serviceZonesByNodePtr_t serviceZonesByNode( new serviceZonesByNode_t() );

    ConfigNodeMap configNodes = brokerConfig->getConfigNodeMap();
    for( auto iter = configNodes.begin(); iter != configNodes.end(); iter++ )
    {
        serviceZonesByNode->insert( make_pair( iter->first, iter->second->getServiceZoneList() ) );
    }

    setServiceZonesByNode( serviceZonesByNode );

    // Lock mutex and mark that the configuration has changed
    unique_lock<mutex> lck( m_mutex );
    m_brokerConfigChanged = true;    
}

/** {@inheritDoc} */
void ServiceRegistry::clearServiceZones()
{
    if( SL_LOG.isDebugEnabled() )
        SL_START << "ServiceRegistry::clearServiceZones" << SL_DEBUG_END;

    for( auto iter = m_servicesByTopic.begin(); iter != m_servicesByTopic.end(); iter++ )
    {
        iter->second->clearServiceZones();
    }
}

/** {@inheritDoc} */
void ServiceRegistry::onCoreMaintenance( time_t time )
{
    if( ( time - m_ttlCheckTime ) >= 
        ( BrokerSettings::getTtlCheckIntervalMins() * 60 ) )
    {
        if( SL_LOG.isDebugEnabled() )
            SL_START << "Checking Service TTLs: time=" << time << SL_DEBUG_END;

        // Update last check time
        m_ttlCheckTime = time;

        // Check TTLs for services
        checkServiceTtls();
    }

    // Lock mutex and check if configuration has changed
    bool configChanged = false;
    {
        unique_lock<mutex> lck( m_mutex );
        if( m_brokerConfigChanged )
        {
            m_brokerConfigChanged = false;
            configChanged = true;
        }
    }

    if( configChanged )
    {
        if( SL_LOG.isDebugEnabled() )
            SL_START << "Broker configuration has changed, clearing service zones." 
                << SL_DEBUG_END;
        clearServiceZones();
    }
}

/** {@inheritDoc} */
std::set<std::string> ServiceRegistry::getRequestPrefixesForEvent( const std::string& eventTopic ) const
{
    auto find = m_eventToRequestPrefixes.find( eventTopic );
    if( find != m_eventToRequestPrefixes.end() )
    {
        return find->second;
    }

    return std::set<std::string>();
}

/** {@inheritDoc} */
void ServiceRegistry::rebuildEventToRequestPrefixMap()
{
    // Clear map
    m_eventToRequestPrefixes.clear();
    eventToRequestPrefixes_t acceptedByClient;
    acceptedByClient.swap( m_eventToRequestPrefixesByClient );

    // Walk currently registered service and add mapping. The services whose prefix has been accepted
    // so far come first: the order of the services is arbitrary, so another selection would remain
    // of the prefixes of a client that has too many.
    for( int accepted = 1; accepted >= 0; accepted-- )
    {
        for( auto serviceIter = m_servicesById.begin();
                serviceIter != m_servicesById.end(); serviceIter++ )
        {
            const serviceRegistrationPtr_t& reg = serviceIter->second;
            if( BrokerSettings::isMultiTenantModeEnabled() && !reg->isOps() )
            {
                continue;
            }

            auto prefix = reg->getMetaData().find( EVENT_TO_REQUEST_PREFIX_PROP );
            auto client = acceptedByClient.find( reg->getClientGuid() );
            const bool isAccepted = prefix != reg->getMetaData().end() &&
                client != acceptedByClient.end() && client->second.count( prefix->second ) > 0;
            if( isAccepted == ( accepted == 1 ) )
            {
                addEventToRequestPrefix( reg, false );
            }
        }
    }
}

/** {@inheritDoc} */
bool ServiceRegistry::isEventToRequestTopicAllowed( const std::string& eventTopic )
{
    // Broker events are never transformed. ('+' is not a wildcard in DXL)
    if( eventTopic.empty() ||
        eventTopic.find( '+' ) != std::string::npos ||
        strncmp( eventTopic.c_str(), DXL_BROKER_EVENT_PREFIX, DXL_BROKER_EVENT_PREFIX_LEN ) == 0 )
    {
        return false;
    }

    const size_t poundPos = eventTopic.find( '#' );
    if( poundPos == std::string::npos )
    {
        return true;
    }

    // A wildcard must be the last level ("/foo/#"), and must not match every topic ("#", "/#")
    return poundPos == eventTopic.length() - 1 &&
        poundPos > 1 &&
        eventTopic[ poundPos - 1 ] == '/';
}

/** {@inheritDoc} */
void ServiceRegistry::addEventToRequestPrefix( const serviceRegistrationPtr_t& regPtr, bool warn )
{
    const unordered_map<std::string, std::string>& md = regPtr->getMetaData();

    auto eventToRequestPrefix = md.find( EVENT_TO_REQUEST_PREFIX_PROP );
    if( eventToRequestPrefix == md.end() )
    {
        return;
    }

    // The prefix becomes the start of the topic of the request, which must not be a wildcard and is
    // limited in length and levels
    const std::string& prefix = eventToRequestPrefix->second;
    const bool isPrefixValid = !prefix.empty() && isTopicValid( prefix ) &&
        prefix.find_first_of( "#+" ) == std::string::npos;

    // The number of prefixes per client (all connections with the same certificate) is limited
    bool isPrefixAllowed = false;
    if( isPrefixValid )
    {
        std::set<std::string>& clientPrefixes = m_eventToRequestPrefixesByClient[ regPtr->getClientGuid() ];
        if( clientPrefixes.size() < EVENT_TO_REQUEST_MAX_PREFIXES_PER_CLIENT )
        {
            clientPrefixes.insert( prefix );
        }
        isPrefixAllowed = clientPrefixes.count( prefix ) > 0;
    }

    size_t added = 0;
    size_t ignored = 0;
    const size_t topicLen = strlen( EVENT_TO_REQUEST_TOPIC_PROP );
    for( auto mdItr = md.begin(); mdItr != md.end(); ++mdItr )
    {
        if( strncmp( mdItr->first.c_str(), EVENT_TO_REQUEST_TOPIC_PROP, topicLen ) == 0 )
        {
            if( isPrefixAllowed && isEventToRequestTopicAllowed( mdItr->second ) &&
                isTopicValid( prefix + mdItr->second ) )
            {
                added++;
                m_eventToRequestPrefixes[ mdItr->second ].insert( prefix );
            }
            else
            {
                ignored++;
            }
        }
    }

    // The values are chosen by the client: log their number, not their content
    if( warn && ignored > 0 && SL_LOG.isWarnEnabled() )
    {
        SL_START << "Ignoring " << ignored << " event to request topic(s) of a service of client "
            << regPtr->getClientGuid() << " (invalid or too long topic or prefix, or more than "
            << EVENT_TO_REQUEST_MAX_PREFIXES_PER_CLIENT << " prefixes over all connections of this client)"
            << SL_WARN_END;
    }

    if( added > 0 && SL_LOG.isDebugEnabled() )
        SL_START << "Added " << added << " event to request topic(s) for prefix: " << prefix <<
            ", mapSize: " << m_eventToRequestPrefixes.size() << SL_DEBUG_END;
}

/** {@inheritDoc} */
ostream& operator<<( ostream &out, const ServiceRegistry &reg )
{
    out << "Service registry: " << endl;
    for( auto iter = reg.m_servicesById.begin(); 
        iter != reg.m_servicesById.end(); iter++ )
    {
        out << *(iter->second) << endl;
    }

    out << "\t" << "By service type: " << endl;
    for( auto iter = reg.m_servicesByType.begin();
        iter != reg.m_servicesByType.end(); iter = 
        reg.m_servicesByType.upper_bound( iter->first ) )
    {
        string type = iter->first;
        out << "\t\t" << type << ":" << endl;
        auto serviceRet = reg.m_servicesByType.equal_range( type );
        for( auto serviceIter = serviceRet.first; serviceIter != serviceRet.second; serviceIter++ )
        {
            out << "\t\t\t" << serviceIter->second->getServiceGuid() << endl;
        }
    }

    out << "\t" << "By channels (topics): " << endl;
    for( auto iter = reg.m_servicesByTopic.begin();
        iter != reg.m_servicesByTopic.end(); iter++ )
    {
        string topic = iter->first;
        out << "\t\t" << topic << ":" << endl;
        const set<serviceRegistrationPtr_t> services = iter->second->getServices();
        for( auto serviceIter = services.begin(); serviceIter != services.end(); serviceIter++ )
        {
            out << "\t\t\t" << (*serviceIter)->getServiceGuid() << endl;
        }
    }
                
    return out;
}

}
}
}
