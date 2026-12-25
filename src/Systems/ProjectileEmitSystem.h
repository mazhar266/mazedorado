#ifndef PROJECTILEEMITSYSTEM_H
#define PROJECTILEEMITSYSTEM_H

#include "../ECS/ECS.h"
#include "../EventBus/EventBus.h"
#include "../Events/KeyPressedEvent.h"
#include "../Components/TransformComponent.h"
#include "../Components/RigidBodyComponent.h"
#include "../Components/SpriteComponent.h"
#include "../Components/BoxColliderComponent.h"
#include "../Components/ProjectileComponent.h"
#include "../Components/ProjectileEmitterComponent.h"
#include "../Components/CameraFollowComponent.h"
#include <SDL2/SDL.h>

class ProjectileEmitSystem: public System {
    public:
        ProjectileEmitSystem() {
            RequireComponent<ProjectileEmitterComponent>();
            RequireComponent<TransformComponent>();
        }

        void SubscribeToEvents(std::unique_ptr<EventBus>& eventBus) {
            eventBus->SubscribeToEvent<KeyPressedEvent>(this, &ProjectileEmitSystem::OnKeyPressed);
        }

        // Sign of the velocity on each axis, or the fallback when the entity is not moving
        static glm::vec2 GetDirection(const glm::vec2& velocity, const glm::vec2& fallback) {
            glm::vec2 direction(
                (velocity.x > 0) - (velocity.x < 0),
                (velocity.y > 0) - (velocity.y < 0)
            );
            return (direction.x == 0 && direction.y == 0) ? fallback : direction;
        }

        void OnKeyPressed(KeyPressedEvent& event) {
            if (event.symbol == SDLK_SPACE) {
                for (auto entity: GetSystemEntities()) {
                    if (entity.HasTag("player")) {
                        const auto projectileEmitter = entity.GetComponent<ProjectileEmitterComponent>();
                        const auto transform = entity.GetComponent<TransformComponent>();
                        const auto rigidbody = entity.GetComponent<RigidBodyComponent>();

                        // If parent entity has sprite, start the projectile position in the middle of the entity
                        glm::vec2 projectilePosition = transform.position;
                        if (entity.HasComponent<SpriteComponent>()) {
                            auto sprite = entity.GetComponent<SpriteComponent>();
                            projectilePosition.x += (transform.scale.x * sprite.width / 2);
                            projectilePosition.y += (transform.scale.y * sprite.height / 2);
                        }

                        // If parent entity direction is controlled by the keyboard keys, modify the direction of the projectile accordingly
                        glm::vec2 projectileVelocity = projectileEmitter.projectileVelocity;
                        glm::vec2 direction = GetDirection(rigidbody.velocity, projectileEmitter.facingDirection);
                        projectileVelocity.x = projectileEmitter.projectileVelocity.x * direction.x;
                        projectileVelocity.y = projectileEmitter.projectileVelocity.y * direction.y;
                    
                        // Create new projectile entity and add it to the world
                        Entity projectile = entity.registry->CreateEntity();
                        projectile.Group("projectiles");
                        projectile.AddComponent<TransformComponent>(projectilePosition, glm::vec2(1.0, 1.0), 0.0);
                        projectile.AddComponent<RigidBodyComponent>(projectileVelocity);
                        projectile.AddComponent<SpriteComponent>("bullet-texture", 4, 4, 4);
                        projectile.AddComponent<BoxColliderComponent>(4, 4);
                        projectile.AddComponent<ProjectileComponent>(projectileEmitter.isFriendly, projectileEmitter.hitPercentDamage, projectileEmitter.projectileDuration);
                    }
                }
            }
        }
        
        void Update(std::unique_ptr<Registry>& registry) {
            for (auto entity: GetSystemEntities()) {
                auto& projectileEmitter = entity.GetComponent<ProjectileEmitterComponent>();
                const auto transform = entity.GetComponent<TransformComponent>();

                // Remember which way the entity was last moving
                if (entity.HasComponent<RigidBodyComponent>()) {
                    const auto rigidbody = entity.GetComponent<RigidBodyComponent>();
                    projectileEmitter.facingDirection = GetDirection(rigidbody.velocity, projectileEmitter.facingDirection);
                }

                // If emission frequency is zero, bypass re-emission logic
                if (projectileEmitter.repeatFrequency == 0) {
                    continue;
                }

                // Check if its time to re-emit a new projectile
                if (SDL_GetTicks() - projectileEmitter.lastEmissionTime > projectileEmitter.repeatFrequency) {
                    glm::vec2 projectilePosition = transform.position;
                    if (entity.HasComponent<SpriteComponent>()) {
                        const auto sprite = entity.GetComponent<SpriteComponent>();
                        projectilePosition.x += (transform.scale.x * sprite.width / 2);
                        projectilePosition.y += (transform.scale.y * sprite.height / 2);
                    }

                    // Add a new projectile entity to the registry
                    Entity projectile = registry->CreateEntity();
                    projectile.Group("projectiles");
                    projectile.AddComponent<TransformComponent>(projectilePosition, glm::vec2(1.0, 1.0), 0.0);
                    projectile.AddComponent<RigidBodyComponent>(projectileEmitter.projectileVelocity);
                    projectile.AddComponent<SpriteComponent>("bullet-texture", 4, 4, 4);
                    projectile.AddComponent<BoxColliderComponent>(4, 4);
                    projectile.AddComponent<ProjectileComponent>(projectileEmitter.isFriendly, projectileEmitter.hitPercentDamage, projectileEmitter.projectileDuration);
                
                    // Update the projectile emitter component last emission to the current milliseconds
                    projectileEmitter.lastEmissionTime = SDL_GetTicks();
                }
            }
        }
};

#endif
