#pragma once
#include "Entity.h"
#include "Vector2.h"
#include "SerializableScript.h"

constexpr float GRAVITY = 10.0f;

class Rigidbody : public SerializableScript
{
public:
    Rigidbody();
    virtual ~Rigidbody() = default;
    Rigidbody(float gravityScale);

    bool Init() override final;

    // Integration runs on the fixed physics tick.
    void fixedUpdate(float fixedDt) override final;
    
    void SetForce(const Vector2F force);
    void SetForce(float x, float y);
    void AddForce(const Vector2F force);
    void AddInitialForce(Vector2F f);


    Vector2F GetForce();
    Vector2F GetInitialForce() { return initialForce; }
    Vector2F GetVelocity();
	
    
    
    float GetMass() { return mass; }
    void SetMass(float m) { mass = m; }

    float GetGravityScale() { return gravityScale; }
    void SetGravityScale(float g) { gravityScale = g; }

    float GetBounciness() { return bounciness; }
    void SetBounciness(float b) { bounciness = b; }

    float GetFriction() { return friction; }
    void SetFriction(float f) { friction = f; }

    bool IsStatic() { return isStatic; }        
    void SetStatic(bool s) { isStatic = s; }

    bool IsKinematic() { return isKinematic; }
    void SetKinematic(bool k) { isKinematic = k; }

    bool UsesGravity() { return useGravity; }

    // Render-only smoothing: draw between the last two physics positions.
    // Enable for bodies moved only by physics (e.g. bullets). Leave off for
    // bodies a script also moves in update(), or they will jitter.
    bool GetInterpolate() const { return interpolate; }
    void SetInterpolate(bool value) { interpolate = value; }

    // World position to draw at, blended by alpha in [0,1] between the
    // position before the last physics step and the current one. Returns
    // false until the body has taken a physics step.
    bool GetInterpolatedPosition(float alpha, Vector2F &out);

    // Call after teleporting a body so it doesn't streak from the old spot.
    void ResetInterpolation() { hasPreviousPosition = false; }
    void SetUseGravity(bool g) { useGravity = g; }


private:
    float mass = 1.0f;
    float gravityScale = 1.0f;
    float bounciness = 0.0f;
    float friction = 0.5f; 
    bool isStatic = false;
    bool isKinematic = false;
    bool useGravity = true;
    bool interpolate = false;

    Vector2F previousPosition;
    bool hasPreviousPosition = false;


    Vector2F drag = Vector2F();
    Vector2F force = Vector2F();
    bool firstUpdate = true;
    Vector2F initialForce;
    Vector2F velocity = Vector2F();
};